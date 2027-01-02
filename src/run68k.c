#include <exec/emulation.h>
#include <exec/execbase.h>

#include "runppc.h"

#define LVO_OpenLibrary       (-552)
#define LVO_OldOpenLibrary    (-408)
#define LVO_LoadSeg           (-150)
#define LVO_DOSPrivate1       (-162)
#define LVO_InternalLoadSeg   (-756)
#define LVO_NewLoadSeg        (-768)
#define LVO_SetJoyPortAttrsA  (-132)

#define NAME_LOWL             0x6c6f776c
#define LOWLEVEL_ATTRS        664

struct Workspace
{
    ULONG Regs[16];
    ULONG FRegs[16];
};

struct StackCall
{
    APTR  Code;
    APTR  Args;
    ULONG Longs;
    ULONG Regs[15];
};

_Static_assert(offsetof(struct StackCall, Regs) == 12, "StackCall.Regs");

#define STACK_STUB(size) \
{ \
    0x4fef, (UWORD)-(size), \
    0x224f, \
    0x206e, 0x0004, \
    0x202e, 0x0008, \
    0x22d8, \
    0x5380, \
    0x66fa, \
    0x487a, 0x0010, \
    0x2f16, \
    0x4cee, 0x3fff, 0x000c, \
    0x2c6e, 0x0044, \
    0x4e75, \
    0x4fef, (size), \
    0x4e75 \
}

static const struct
{
    ULONG Size;
    UWORD Code[22];
}
StackStubs[] =
{
    { 64,    STACK_STUB(64) },
    { 512,   STACK_STUB(512) },
    { 4096,  STACK_STUB(4096) },
    { 32752, STACK_STUB(32752) }
};

#define STUB_COUNT (sizeof(StackStubs) / sizeof(StackStubs[0]))

static APTR FindStub(ULONG size)
{
    for (ULONG i = 0; i < STUB_COUNT; i++)
    {
        if (size <= StackStubs[i].Size)
        {
            return (APTR)StackStubs[i].Code;
        }
    }
    return NULL;
}

static BOOL LoadsCode(const struct WarpBase *base, const struct PPCArgs *args)
{
    if (args->Code == base->IExec->Data.LibBase)
    {
        return (args->Offset == LVO_OpenLibrary) || (args->Offset == LVO_OldOpenLibrary);
    }
    if (args->Code == base->IDOS->Data.LibBase)
    {
        return (args->Offset == LVO_LoadSeg) || (args->Offset == LVO_DOSPrivate1) ||
               (args->Offset == LVO_InternalLoadSeg) || (args->Offset == LVO_NewLoadSeg);
    }
    return FALSE;
}

static BOOL IsBrokenLowlevel(const struct PPCArgs *args)
{
    if (args->Offset != LVO_SetJoyPortAttrsA)
    {
        return FALSE;
    }

    const ULONG *name = (const ULONG *)((struct Library *)args->Code)->lib_Node.ln_Name;

    return name && (*name == NAME_LOWL) && !*(const ULONG *)((ULONG)args->Code + LOWLEVEL_ATTRS);
}

LONG WarpRunCode68K(struct WarpBase *base, struct PPCArgs *args)
{
    struct ExecIFace *IExec = base->IExec;
    struct Workspace *emu = ((struct ExecBase *)IExec->Data.LibBase)->EmuWS;
    struct Workspace saved;
    struct StackCall call;
    APTR stub = NULL;
    ULONG result;

    if (args->Stack && args->StackSize)
    {
        stub = FindStub(args->StackSize);
        if (!stub)
        {
            return PPERR_MISCERR;
        }
        call.Code = (APTR)((ULONG)args->Code + args->Offset);
        call.Args = (APTR)((ULONG)args->Stack + ARGS_OFFSET_68K);
        call.Longs = (args->StackSize + 3) / 4;
        IExec->CopyMem(args->Regs, call.Regs, sizeof(call.Regs));
    }

    IExec->CopyMem(emu, &saved, sizeof(saved));
    IExec->CopyMem(args->FRegs, emu->FRegs, sizeof(args->FRegs));

    if (stub)
    {
        result = IExec->EmulateTags(stub, ET_RegisterA6, &call, TAG_DONE);
    }
    else
    {
        IExec->CopyMem(args->Regs, emu->Regs, sizeof(args->Regs));
        result = IExec->EmulateTags(args->Code, ET_Offset, args->Offset, TAG_DONE);
    }

    IExec->CopyMem(emu->Regs, args->Regs, sizeof(args->Regs));
    args->Regs[0] = result;
    IExec->CopyMem(emu->FRegs, args->FRegs, sizeof(args->FRegs));
    IExec->CopyMem(&saved, emu, sizeof(saved));

    if (LoadsCode(base, args))
    {
        IExec->CacheClearU();
    }
    return PPERR_SUCCESS;
}

LONG WarpRun68K(struct WarpBase *base, struct PPCArgs *args)
{
    if (!args->Code || IsBrokenLowlevel(args))
    {
        return PPERR_MISCERR;
    }
    if (base->IExec->FindTask(NULL)->tc_Node.ln_Type != NT_PROCESS)
    {
        return PPERR_MISCERR;
    }
    if (WarpFindAsync(base, SIDE_68K))
    {
        return PPERR_ASYNCERR;
    }
    if (args->Flags & PPF_ASYNC)
    {
        if (args->Stack && !FindStub(args->StackSize))
        {
            return PPERR_MISCERR;
        }
        return WarpCallAsync(base, SIDE_68K, args);
    }
    return WarpRunCode68K(base, args);
}

LONG WarpWaitFor68K(struct WarpBase *base, struct PPCArgs *args)
{
    return WarpWaitAsync(base, SIDE_68K, args);
}
