#include <exec/memory.h>
#include <exec/ports.h>
#include <dos/dosextens.h>
#include <dos/dostags.h>

#include "runppc.h"

#define NT_PPCTASK          100

#define TASKATTR_CODE       0x80100000
#define TASKATTR_EXITCODE   0x80100001
#define TASKATTR_NAME       0x80100002
#define TASKATTR_PRI        0x80100003
#define TASKATTR_STACKSIZE  0x80100004
#define TASKATTR_R2         0x80100005
#define TASKATTR_R3         0x80100006
#define TASKATTR_R10        0x8010000D
#define TASKATTR_MOTHERPRI  0x8010000F
#define TASKATTR_NICE       0x80100012
#define TASKATTR_INHERITR2  0x80100013
#define TASKATTR_NOTIFYMSG  0x80100015

#define MIN_STACK           0x10000
#define ASYNC_STACK         0x80000
#define NICE_LIMIT          20
#define MAX_PRI             127
#define MIN_PRI             -128

#define TASK_COPY_START     12
#define TASK_SIZE           92

#define WIPEOUT_MIXER       "wo2097_mixer"

#pragma pack(2)

struct TaskPtr
{
    struct Node      Node;
    struct WarpTask *Task;
};

struct WarpTask
{
    union
    {
        struct Node  Node;
        struct Task  Task;
        UBYTE        Bytes[TASK_SIZE];
    }                Exec;
    ULONG            StackSize;
    APTR             StackMem;
    APTR             ContextMem;
    struct Task     *Target;
    UBYTE            Private1[80];
    struct WarpBase *PowerPCBase;
    UBYTE            Private2[16];
    ULONG            Id;
    LONG             Nice;
    struct MsgPort  *MsgPort;
    struct List      TaskPools;
    UBYTE            Private3[8];
    struct Message  *NotifyMsg;
    UBYTE            Private4[2];
    struct Task     *Process;
    APTR             StackFrame;
    struct TaskArgs *Args;
    struct TaskPtr   Link;
    UBYTE            Pad[2];
};

#pragma pack()

struct TaskArgs
{
    struct PPCArgs    Call;
    APTR              ExitCode;
    struct WarpTask  *Task;
    struct AsyncCall *Async;
};

#define TASK_OFFSET(field, offset) \
    _Static_assert(offsetof(struct WarpTask, field) == (offset), "WarpTask." #field)

_Static_assert(sizeof(struct TaskPtr) == 18, "TaskPtr size");
_Static_assert(offsetof(struct Task, tc_UserData) == TASK_SIZE - 4, "Task size");
TASK_OFFSET(StackSize,    92);
TASK_OFFSET(Target,      104);
TASK_OFFSET(PowerPCBase, 188);
TASK_OFFSET(Id,          208);
TASK_OFFSET(Nice,        212);
TASK_OFFSET(MsgPort,     216);
TASK_OFFSET(TaskPools,   220);
TASK_OFFSET(NotifyMsg,   242);
TASK_OFFSET(Process,     248);
TASK_OFFSET(StackFrame,  252);
TASK_OFFSET(Args,        256);

struct TaskOptions
{
    struct PPCArgs   Call;
    APTR             ExitCode;
    CONST_STRPTR     Name;
    struct Message  *NotifyMsg;
    ULONG            StackSize;
    LONG             Pri;
    LONG             Nice;
    BOOL             MotherPri;
    BOOL             InheritR2;
    struct AsyncCall *Async;
};

void NewProc(void);
void WarpLeaveTask(struct WarpTask *task) __attribute__((noreturn));

struct WarpTask *WarpTaskBegin(struct WarpBase *base);
void WarpTaskRun(struct WarpBase *base, struct WarpTask *task);
void WarpTaskEnd(struct WarpBase *base, struct WarpTask *task);

struct Task *WarpRealTask(struct Task *task)
{
    return (task->tc_Node.ln_Type == NT_PPCTASK) ? ((struct WarpTask *)task)->Target : task;
}

static void LockLists(struct WarpBase *base)
{
    for (;;)
    {
        base->IExec->Disable();
        if (base->IExec->AttemptSemaphore(&base->TaskSem))
        {
            return;
        }
        base->IExec->Enable();
        base->IDOS->Delay(1);
    }
}

static void UnlockLists(struct WarpBase *base)
{
    base->IExec->ReleaseSemaphore(&base->TaskSem);
    base->IExec->Enable();
}

static struct WarpTask *NextTask(struct WarpTask *task)
{
    return (struct WarpTask *)task->Exec.Node.ln_Succ;
}

static struct WarpTask *FirstTask(struct WarpBase *base)
{
    return (struct WarpTask *)base->TaskList.mlh_Head;
}

static BOOL IsListed(struct WarpBase *base, const struct WarpTask *wanted)
{
    for (struct WarpTask *task = FirstTask(base); NextTask(task); task = NextTask(task))
    {
        if (task == wanted)
        {
            return TRUE;
        }
    }
    return FALSE;
}

static struct WarpTask *FindByProcess(struct WarpBase *base, const struct Task *process)
{
    for (struct WarpTask *task = FirstTask(base); NextTask(task); task = NextTask(task))
    {
        if (task->Process == process)
        {
            return task;
        }
    }
    return NULL;
}

static struct WarpTask *FindById(struct WarpBase *base, ULONG id)
{
    for (struct WarpTask *task = FirstTask(base); NextTask(task); task = NextTask(task))
    {
        if (task->Id == id)
        {
            return task;
        }
    }
    return NULL;
}

static void AddToLists(struct WarpBase *base, struct WarpTask *task)
{
    task->Id = ++base->LastTaskId;
    task->Link.Task = task;
    task->Link.Node.ln_Name = task->Exec.Node.ln_Name;
    base->IExec->AddTail((struct List *)&base->TaskList, &task->Exec.Node);
    base->IExec->AddTail((struct List *)&base->PseudoTaskList, &task->Link.Node);
}

static void RemoveFromLists(struct WarpBase *base, struct WarpTask *task)
{
    base->IExec->Remove(&task->Exec.Node);
    base->IExec->Remove(&task->Link.Node);
    if (task->Args)
    {
        base->LibNode.lib_OpenCnt--;
    }
}

static struct WarpTask *AllocTask(struct WarpBase *base)
{
    struct WarpTask *task = base->IExec->AllocVec(sizeof(struct WarpTask), MEMF_SHARED | MEMF_CLEAR);

    if (task)
    {
        struct List *pools = &task->TaskPools;

        pools->lh_Head = (struct Node *)&pools->lh_Tail;
        pools->lh_TailPred = (struct Node *)&pools->lh_Head;
        task->PowerPCBase = base;
        task->Exec.Node.ln_Type = NT_PPCTASK;
    }
    return task;
}

static void FillTask(struct WarpTask *task, struct Task *source)
{
    const ULONG *from = (const ULONG *)((const UBYTE *)source + TASK_COPY_START);
    ULONG *to = (ULONG *)(task->Exec.Bytes + TASK_COPY_START);

    for (ULONG i = 0; i < (TASK_SIZE - TASK_COPY_START) / sizeof(ULONG); i++)
    {
        to[i] = from[i];
    }
    task->Exec.Node.ln_Type = NT_PPCTASK;
    task->Exec.Node.ln_Pri = source->tc_Node.ln_Pri;
    task->Exec.Node.ln_Name = source->tc_Node.ln_Name;
    task->Link.Node.ln_Name = source->tc_Node.ln_Name;
    task->StackMem = source->tc_SPLower;
    task->StackSize = (ULONG)source->tc_SPUpper - (ULONG)source->tc_SPLower;
    task->MsgPort = &((struct Process *)source)->pr_MsgPort;
    task->Target = source;
}

void WarpUpdateTaskStack(struct WarpBase *base, struct Task *process)
{
    struct ExecIFace *IExec = base->IExec;

    IExec->Disable();
    for (struct WarpTask *task = FirstTask(base); NextTask(task); task = NextTask(task))
    {
        if ((task->Process == process) && (task->Target == process))
        {
            task->Exec.Task.tc_SPLower = process->tc_SPLower;
            task->Exec.Task.tc_SPUpper = process->tc_SPUpper;
            task->StackMem = process->tc_SPLower;
            task->StackSize = (ULONG)process->tc_SPUpper - (ULONG)process->tc_SPLower;
        }
    }
    IExec->Enable();
}

static void FreeTask(struct WarpBase *base, struct WarpTask *task)
{
    struct ExecIFace *IExec = base->IExec;
    struct Message *message = task->NotifyMsg;

    if (task->Args && task->Args->Async)
    {
        WarpAsyncDone(base, task->Args->Async, &task->Args->Call);
    }
    IExec->FreeVec(task->Args);
    IExec->FreeVec(task);

    if (message && message->mn_ReplyPort)
    {
        IExec->PutMsg(message->mn_ReplyPort, message);
    }
}

static void FreeFoundTasks(struct WarpBase *base, const struct Task *process)
{
    struct WarpTask *task;

    do
    {
        LockLists(base);
        for (task = FirstTask(base); NextTask(task); task = NextTask(task))
        {
            if ((task->Process == process) && !task->Args)
            {
                break;
            }
        }
        if (NextTask(task))
        {
            RemoveFromLists(base, task);
        }
        else
        {
            task = NULL;
        }
        UnlockLists(base);
        base->IExec->FreeVec(task);
    }
    while (task);
}

void WarpLastClose(struct WarpBase *base)
{
    struct WarpTask *task;

    do
    {
        task = NULL;
        LockLists(base);
        if (!base->LibNode.lib_OpenCnt && NextTask(FirstTask(base)))
        {
            task = FirstTask(base);
            RemoveFromLists(base, task);
        }
        UnlockLists(base);
        base->IExec->FreeVec(task);
    }
    while (task);

    WarpFreeDoneCalls(base);
}

static LONG Limit(LONG value, LONG low, LONG high)
{
    return (value < low) ? low : (value > high) ? high : value;
}

static void ReadTags(struct WarpBase *base, struct TaskOptions *options, struct TagItem *tags)
{
    struct TagItem *tag;

    while ((tag = base->IUtility->NextTagItem(&tags)))
    {
        ULONG data = tag->ti_Data;

        switch (tag->ti_Tag)
        {
            case TASKATTR_CODE:
                options->Call.Code = (APTR)data;
                break;

            case TASKATTR_EXITCODE:
                options->ExitCode = (APTR)data;
                break;

            case TASKATTR_NAME:
                options->Name = (CONST_STRPTR)data;
                break;

            case TASKATTR_PRI:
                options->Pri = (LONG)data;
                break;

            case TASKATTR_STACKSIZE:
                if (data > MIN_STACK)
                {
                    options->StackSize = (data + 15) & ~15UL;
                }
                break;

            case TASKATTR_R2:
                options->Call.Regs[12] = data;
                break;

            case TASKATTR_R3 ... TASKATTR_R10:
                options->Call.Regs[tag->ti_Tag - TASKATTR_R3] = data;
                break;

            case TASKATTR_MOTHERPRI:
                options->MotherPri = (data != 0);
                break;

            case TASKATTR_NICE:
                options->Nice = Limit((LONG)data, -NICE_LIMIT, NICE_LIMIT);
                break;

            case TASKATTR_INHERITR2:
                options->InheritR2 = (data != 0);
                break;

            case TASKATTR_NOTIFYMSG:
                options->NotifyMsg = (struct Message *)data;
                break;
        }
    }
}

static LONG StartPriority(struct WarpBase *base, struct TaskOptions *options)
{
    if (!options->MotherPri)
    {
        return Limit(options->Pri - (options->Nice > 0), MIN_PRI, MAX_PRI);
    }

    struct Task *self = base->IExec->FindTask(NULL);

    base->IExec->Disable();
    struct WarpTask *mother = FindByProcess(base, self);
    options->Nice = mother ? mother->Nice : 0;
    base->IExec->Enable();

    return self->tc_Node.ln_Pri;
}

static BOOL SameName(CONST_STRPTR a, CONST_STRPTR b)
{
    while (*a && (*a == *b))
    {
        a++;
        b++;
    }
    return *a == *b;
}

static void TaskGone(int32 result, int32 id, struct ExecBase *sysBase);

static struct Task *StartProcess(struct WarpBase *base, const struct TaskOptions *options,
                                 LONG pri, struct TaskArgs *args)
{
    const struct TagItem tags[] =
    {
        { NP_Entry,     (ULONG)NewProc },
        { NP_Name,      (ULONG)options->Name },
        { NP_StackSize, options->StackSize },
        { NP_Priority,  (ULONG)pri },
        { NP_EntryData, (ULONG)args },
        { NP_Child,     TRUE },
        { NP_FinalCode, (ULONG)TaskGone },
        { NP_FinalData, args->Task->Id },
        { TAG_DONE,     0 }
    };

    return (struct Task *)base->IDOS->CreateNewProc(tags);
}

static struct WarpTask *StartTask(struct WarpBase *base, const struct TaskOptions *options, LONG pri, BOOL wipeOut)
{
    struct ExecIFace *IExec = base->IExec;
    struct WarpTask *task = AllocTask(base);

    if (!task)
    {
        return NULL;
    }

    struct TaskArgs *args = IExec->AllocVec(sizeof(struct TaskArgs), MEMF_SHARED | MEMF_CLEAR);
    if (!args)
    {
        IExec->FreeVec(task);
        return NULL;
    }

    IExec->CopyMem(&options->Call, &args->Call, sizeof(args->Call));
    args->Task = task;
    args->ExitCode = options->ExitCode;
    args->Async = options->Async;

    task->Args = args;
    task->NotifyMsg = options->NotifyMsg;
    task->Nice = options->Nice;
    task->Exec.Node.ln_Name = (STRPTR)options->Name;

    LockLists(base);
    AddToLists(base, task);
    base->LibNode.lib_OpenCnt++;
    UnlockLists(base);

    struct Task *process = StartProcess(base, options, pri, args);
    if (!process)
    {
        LockLists(base);
        RemoveFromLists(base, task);
        UnlockLists(base);
        IExec->FreeVec(args);
        IExec->FreeVec(task);
        return NULL;
    }

    struct Task *target = wipeOut ? IExec->FindTask(NULL) : process;

    IExec->Disable();
    if (IsListed(base, task))
    {
        task->Process = process;
        FillTask(task, target);
    }
    IExec->Enable();

    return task;
}

struct WarpTask *WarpCreateTask(struct WarpBase *base, struct TagItem *tags)
{
    register ULONG r2 __asm__("r2");
    ULONG callerR2;
    struct TaskOptions options;

    __asm__ volatile ("mr %0,%1" : "=r" (callerR2) : "r" (r2));

    base->IUtility->ClearMem(&options, sizeof(options));
    options.StackSize = MIN_STACK;
    options.Call.Flags = PPF_LINEAR;
    ReadTags(base, &options, tags);
    if (!options.Call.Code || !options.Name)
    {
        return NULL;
    }
    if (options.InheritR2)
    {
        options.Call.Regs[12] = callerR2;
    }

    LONG pri = StartPriority(base, &options);
    return StartTask(base, &options, pri, SameName(options.Name, WIPEOUT_MIXER));
}

BOOL WarpStartAsync(struct WarpBase *base, struct AsyncCall *call, const struct PPCArgs *args)
{
    struct Task *self = call->Caller;
    struct TaskOptions options;

    base->IUtility->ClearMem(&options, sizeof(options));
    base->IExec->CopyMem(args, &options.Call, sizeof(options.Call));
    options.Name = self->tc_Node.ln_Name ? self->tc_Node.ln_Name : "ReWarp call";
    options.MotherPri = TRUE;
    options.Async = call;
    options.StackSize = ((ULONG)self->tc_SPUpper - (ULONG)self->tc_SPLower + 15) & ~15UL;
    if (options.StackSize < ASYNC_STACK)
    {
        options.StackSize = ASYNC_STACK;
    }

    LONG pri = StartPriority(base, &options);
    return StartTask(base, &options, pri, FALSE) != NULL;
}

struct WarpTask *WarpCreateTask68K(const struct Regs68K *regs)
{
    return WarpCreateTask(regs->A6, (struct TagItem *)regs->A0);
}

struct WarpTask *WarpTaskBegin(struct WarpBase *base)
{
    struct ExecIFace *IExec = base->IExec;
    struct TaskArgs *args = (struct TaskArgs *)base->IDOS->GetEntryData();
    struct WarpTask *task = args->Task;
    struct Task *self = IExec->FindTask(NULL);

    IExec->Disable();
    if (!task->Process)
    {
        task->Process = self;
        FillTask(task, self);
    }
    IExec->Enable();

    return task;
}

void WarpTaskRun(struct WarpBase *base, struct WarpTask *task)
{
    struct TaskArgs *args = task->Args;
    APTR exitCode = args->ExitCode;

    if (args->Async && (args->Async->Side == SIDE_68K))
    {
        WarpRunCode68K(base, &args->Call);
        return;
    }

    WarpRunCode(base, &args->Call);
    if (exitCode)
    {
        args->Call.Code = exitCode;
        WarpRunCode(base, &args->Call);
    }
}

static void EndTaskMemory(struct WarpBase *base, const struct WarpTask *task, struct Task *process)
{
    struct Task *caller = NULL;

    base->IExec->ObtainSemaphore(&base->MemSem);
    WarpAbandonCalls(base, process);
    if (task && task->Args && task->Args->Async)
    {
        caller = task->Args->Async->Caller;
    }
    if (caller)
    {
        WarpGiveTaskMemory(base, process, caller);
    }
    else
    {
        WarpFreeTaskMemory(base, process);
    }
    base->IExec->ReleaseSemaphore(&base->MemSem);
}

static void CleanUpTask(struct WarpBase *base, struct WarpTask *task, struct Task *process)
{
    WarpRestoreStack(base, process, NULL);
    WarpFreeStacks(base, process, NULL);
    EndTaskMemory(base, task, process);
    FreeFoundTasks(base, process);
    FreeTask(base, task);
}

void WarpTaskEnd(struct WarpBase *base, struct WarpTask *task)
{
    struct ExecIFace *IExec = base->IExec;
    struct Task *self = IExec->FindTask(NULL);

    LockLists(base);
    BOOL listed = IsListed(base, task);
    if (listed)
    {
        RemoveFromLists(base, task);
    }
    UnlockLists(base);

    while (!listed)
    {
        IExec->Wait(0);
    }

    CleanUpTask(base, task, self);
}

static BOOL NeighboursMapped(struct WarpBase *base, const struct Node *node)
{
    struct MMUIFace *IMMU = (struct MMUIFace *)base->IExec->GetInterface(base->SysLib, "MMU", 1, NULL);
    BOOL mapped = FALSE;

    if (IMMU)
    {
        mapped = !((IMMU->GetMemoryAttrs(node->ln_Succ, 0) | IMMU->GetMemoryAttrs(node->ln_Pred, 0))
                   & MEMATTRF_NOT_MAPPED);
        base->IExec->DropInterface((struct Interface *)IMMU);
    }
    return mapped;
}

static void UnlinkCrashed(struct WarpBase *base, struct Task *process)
{
    struct Node *node = &process->tc_Node;

    if ((process->tc_State != TS_CRASHED) || !NeighboursMapped(base, node))
    {
        return;
    }

    base->IExec->Disable();
    struct Node *next = node->ln_Succ;
    struct Node *previous = node->ln_Pred;
    if ((process->tc_State == TS_CRASHED) && (next->ln_Pred == node) && (previous->ln_Succ == node))
    {
        previous->ln_Succ = next;
        next->ln_Pred = previous;
        node->ln_Succ = node;
        node->ln_Pred = node;
    }
    base->IExec->Enable();
}

static void TaskGone(int32 result, int32 id, struct ExecBase *sysBase)
{
    (void)result;
    (void)sysBase;

    struct WarpBase *base = WarpLibBase;
    struct Task *process = NULL;

    base->IExec->Disable();
    struct WarpTask *task = FindById(base, id);
    if (task)
    {
        process = task->Process;
    }
    base->IExec->Enable();

    if (process)
    {
        UnlinkCrashed(base, process);
    }
    if (!process || (base->TaskSem.ss_Owner == process) || (base->MemSem.ss_Owner == process))
    {
        return;
    }

    LockLists(base);
    task = FindById(base, id);
    if (task)
    {
        RemoveFromLists(base, task);
    }
    UnlockLists(base);

    if (task)
    {
        CleanUpTask(base, task, process);
    }
}

static void DeleteProcess(struct WarpBase *base, struct WarpTask *task, struct Task *process)
{
    struct ExecIFace *IExec = base->IExec;

    IExec->ObtainSemaphore(&base->MemSem);
    WarpRestoreStack(base, process, NULL);
    IExec->Forbid();
    UnlinkCrashed(base, process);
    IExec->DeleteTask(process);
    IExec->Permit();
    WarpFreeStacks(base, process, NULL);
    EndTaskMemory(base, task, process);
    IExec->ReleaseSemaphore(&base->MemSem);
}

void WarpDeleteTask(struct WarpBase *base, struct WarpTask *task)
{
    struct ExecIFace *IExec = base->IExec;
    struct Task *self = IExec->FindTask(NULL);
    struct Task *process = self;
    BOOL own = !task;

    LockLists(base);
    if (own)
    {
        task = FindByProcess(base, self);
    }
    else if (IsListed(base, task))
    {
        process = task->Process;
        own = (process == self);
    }
    else
    {
        task = NULL;
    }

    if (task && task->Args && own)
    {
        UnlockLists(base);
        WarpLeaveTask(task);
    }
    if (task && process)
    {
        RemoveFromLists(base, task);
    }
    UnlockLists(base);

    if (own)
    {
        WarpRestoreStack(base, self, NULL);
        EndTaskMemory(base, NULL, self);
        FreeFoundTasks(base, self);
        IExec->FreeVec(task);
        IExec->DeleteTask(NULL);
    }
    else if (task && process)
    {
        DeleteProcess(base, task, process);
        FreeFoundTasks(base, process);
        FreeTask(base, task);
    }
}

struct WarpTask *WarpFindTask(struct WarpBase *base, CONST_STRPTR name)
{
    struct ExecIFace *IExec = base->IExec;
    struct WarpTask *task;

    if (name)
    {
        IExec->Disable();
        task = (struct WarpTask *)IExec->FindName((struct List *)&base->TaskList, name);
        IExec->Enable();
        return task;
    }

    struct Task *self = IExec->FindTask(NULL);

    IExec->Disable();
    for (task = FirstTask(base); NextTask(task); task = NextTask(task))
    {
        if ((task->Process == self) && (task->Target == self))
        {
            if (!task->Args)
            {
                FillTask(task, self);
            }
            break;
        }
    }
    if (!NextTask(task))
    {
        task = NULL;
    }
    IExec->Enable();

    if (!task && (task = AllocTask(base)))
    {
        task->Process = self;
        FillTask(task, self);
        LockLists(base);
        AddToLists(base, task);
        UnlockLists(base);
    }
    return task;
}

struct WarpTask *WarpFindTaskByID(struct WarpBase *base, ULONG id)
{
    base->IExec->Disable();
    struct WarpTask *found = FindById(base, id);
    base->IExec->Enable();

    return found;
}

struct TaskPtr *WarpLockTaskList(struct WarpBase *base)
{
    base->IExec->ObtainSemaphore(&base->TaskSem);
    return (struct TaskPtr *)base->PseudoTaskList.mlh_Head;
}

void WarpUnLockTaskList(struct WarpBase *base)
{
    base->IExec->ReleaseSemaphore(&base->TaskSem);
}

LONG WarpSetTaskPri(struct WarpBase *base, struct Task *task, LONG pri)
{
    struct Task *target = WarpRealTask(task);

    if (!target)
    {
        return 0;
    }
    if (target != task)
    {
        task->tc_Node.ln_Pri = (BYTE)pri;
    }
    return base->IExec->SetTaskPri(target, (BYTE)pri);
}

LONG WarpSetNiceValue(struct WarpBase *base, struct WarpTask *task, LONG nice)
{
    if (!task || (task->Exec.Node.ln_Type != NT_PPCTASK))
    {
        return 0;
    }

    LONG old = task->Nice;
    task->Nice = Limit(nice, -NICE_LIMIT, NICE_LIMIT);

    LONG change = (old > 0) - (task->Nice > 0);
    if (change && task->Process)
    {
        LONG pri = Limit(task->Process->tc_Node.ln_Pri + change, MIN_PRI, MAX_PRI);

        task->Exec.Node.ln_Pri = (BYTE)pri;
        base->IExec->SetTaskPri(task->Process, (BYTE)pri);
    }
    return old;
}
