#include <exec/memory.h>

#include "runppc.h"

struct AsyncCall *WarpFindAsync(struct WarpBase *base, enum AsyncSide side)
{
    struct ExecIFace *IExec = base->IExec;
    struct AsyncCall *call, *next, *found = NULL;

    if (!base->AsyncList.mlh_Head->mln_Succ)
    {
        return NULL;
    }

    struct Task *self = IExec->FindTask(NULL);

    IExec->Disable();
    for (call = (struct AsyncCall *)base->AsyncList.mlh_Head;
         (next = (struct AsyncCall *)call->Node.mln_Succ); call = next)
    {
        if ((call->Caller == self) && (call->Side == side))
        {
            found = call;
            break;
        }
    }
    IExec->Enable();

    return found;
}

static void FreeCall(struct WarpBase *base, struct AsyncCall *call)
{
    base->IExec->FreeVec(call->StackCopy);
    base->IExec->FreeVec(call);
}

static struct AsyncCall *TakeDoneCall(struct WarpBase *base)
{
    struct ExecIFace *IExec = base->IExec;
    struct AsyncCall *call, *next, *found = NULL;

    IExec->Disable();
    for (call = (struct AsyncCall *)base->AsyncList.mlh_Head;
         (next = (struct AsyncCall *)call->Node.mln_Succ); call = next)
    {
        if (call->Done)
        {
            IExec->Remove((struct Node *)&call->Node);
            found = call;
            break;
        }
    }
    IExec->Enable();

    return found;
}

static struct AsyncCall *TakeCallOf(struct WarpBase *base, const struct Task *caller)
{
    struct ExecIFace *IExec = base->IExec;
    struct AsyncCall *call, *next, *found = NULL;

    IExec->Disable();
    for (call = (struct AsyncCall *)base->AsyncList.mlh_Head;
         (next = (struct AsyncCall *)call->Node.mln_Succ); call = next)
    {
        if (call->Caller == caller)
        {
            call->Caller = NULL;
            if (call->Done)
            {
                IExec->Remove((struct Node *)&call->Node);
                found = call;
                break;
            }
        }
    }
    IExec->Enable();

    return found;
}

void WarpAbandonCalls(struct WarpBase *base, const struct Task *caller)
{
    struct AsyncCall *call;

    while ((call = TakeCallOf(base, caller)))
    {
        FreeCall(base, call);
    }
}

void WarpFreeDoneCalls(struct WarpBase *base)
{
    struct AsyncCall *call;

    while (!base->LibNode.lib_OpenCnt && (call = TakeDoneCall(base)))
    {
        FreeCall(base, call);
    }
}

static void RemoveCall(struct WarpBase *base, struct AsyncCall *call)
{
    struct ExecIFace *IExec = base->IExec;

    IExec->Disable();
    IExec->Remove((struct Node *)&call->Node);
    IExec->Enable();

    IExec->FreeSignal(call->Signal);
    FreeCall(base, call);
}

LONG WarpCallAsync(struct WarpBase *base, enum AsyncSide side, const struct PPCArgs *args)
{
    struct ExecIFace *IExec = base->IExec;
    struct Task *self = IExec->FindTask(NULL);
    struct PPCArgs copy;

    if (self->tc_Node.ln_Type != NT_PROCESS)
    {
        return PPERR_MISCERR;
    }

    struct AsyncCall *call = IExec->AllocVec(sizeof(struct AsyncCall), MEMF_SHARED | MEMF_CLEAR);
    if (!call)
    {
        return PPERR_MISCERR;
    }

    IExec->CopyMem(args, &copy, sizeof(copy));
    copy.Flags &= ~PPF_ASYNC;

    call->Side = side;
    call->Caller = self;
    call->Signal = IExec->AllocSignal(-1);

    ULONG offset = (side == SIDE_68K) ? ARGS_OFFSET_68K : 0;
    BOOL ready = (call->Signal != -1);
    if (ready && args->Stack && args->StackSize)
    {
        ULONG size = (args->StackSize + 3) & ~3UL;

        call->StackCopy = IExec->AllocVec(size, MEMF_SHARED | MEMF_CLEAR);
        if (call->StackCopy)
        {
            IExec->CopyMem((APTR)((ULONG)args->Stack + offset), call->StackCopy, size);
        }
        else
        {
            ready = FALSE;
        }
        copy.Stack = (APTR)((ULONG)call->StackCopy - offset);
    }

    IExec->Disable();
    IExec->AddTail((struct List *)&base->AsyncList, (struct Node *)&call->Node);
    IExec->Enable();

    if (!ready || !WarpStartAsync(base, call, &copy))
    {
        RemoveCall(base, call);
        return PPERR_MISCERR;
    }
    return PPERR_SUCCESS;
}

void WarpAsyncDone(struct WarpBase *base, struct AsyncCall *call, const struct PPCArgs *result)
{
    struct ExecIFace *IExec = base->IExec;

    IExec->CopyMem(result, &call->Result, sizeof(call->Result));

    IExec->Disable();
    BOOL abandoned = !call->Caller;
    if (abandoned)
    {
        IExec->Remove((struct Node *)&call->Node);
    }
    else
    {
        call->Done = TRUE;
        IExec->Signal(call->Caller, 1UL << call->Signal);
    }
    IExec->Enable();

    if (abandoned)
    {
        FreeCall(base, call);
    }
}

LONG WarpWaitAsync(struct WarpBase *base, enum AsyncSide side, struct PPCArgs *args)
{
    struct ExecIFace *IExec = base->IExec;
    struct AsyncCall *call = WarpFindAsync(base, side);

    if (!call)
    {
        return PPERR_WAITERR;
    }
    while (!call->Done)
    {
        IExec->Wait(1UL << call->Signal);
    }

    args->Code = call->Result.Code;
    args->Offset = call->Result.Offset;
    IExec->CopyMem(call->Result.Regs, args->Regs, sizeof(args->Regs));
    IExec->CopyMem(call->Result.FRegs, args->FRegs, sizeof(args->FRegs));
    RemoveCall(base, call);

    return PPERR_SUCCESS;
}

LONG WarpRunPPC68K(const struct Regs68K *regs)
{
    struct WarpBase *base = regs->A6;
    struct PPCArgs *args = (struct PPCArgs *)regs->A0;

    if (args->Flags & PPF_THROW)
    {
        return PPERR_MISCERR;
    }
    if (WarpFindAsync(base, SIDE_PPC))
    {
        return PPERR_ASYNCERR;
    }
    if (args->Flags & PPF_ASYNC)
    {
        return WarpCallAsync(base, SIDE_PPC, args);
    }

    WarpRunCode(base, args);
    WarpFreeLeftMemory(base, base->IExec->FindTask(NULL));
    return PPERR_SUCCESS;
}

LONG WarpWaitForPPC68K(const struct Regs68K *regs)
{
    return WarpWaitAsync(regs->A6, SIDE_PPC, (struct PPCArgs *)regs->A0);
}
