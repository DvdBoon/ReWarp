#include <exec/memory.h>
#include <exec/exectags.h>

#include "warpbase.h"

#define MEMERR_SUCCESS      0

#define MIN_ALIGNMENT       32

struct TaskMemory
{
    struct MinNode  Node;
    struct Task    *Owner;
    APTR            Block;
    ULONG           Left;
    ULONG           Pad[3];
};

_Static_assert(sizeof(struct TaskMemory) == MIN_ALIGNMENT, "TaskMemory size");

static volatile ULONG LeftBlocks;

APTR WarpAllocAligned(struct WarpBase *base, ULONG size, ULONG flags, ULONG alignment)
{
    const struct TagItem tags[] =
    {
        { AVT_Type,      MEMF_SHARED },
        { AVT_Alignment, alignment },
        { (flags & MEMF_CLEAR) ? AVT_ClearWithValue : TAG_IGNORE, 0 },
        { TAG_DONE,      0 }
    };

    return base->IExec->AllocVecTagList(size, tags);
}

APTR WarpAllocVec32(const struct Regs68K *regs)
{
    return WarpAllocAligned(regs->A6, regs->D0, regs->D1, MIN_ALIGNMENT);
}

void WarpFreeVec32(const struct Regs68K *regs)
{
    regs->A6->IExec->FreeVec((APTR)regs->A1);
}

APTR WarpAllocVec(struct WarpBase *base, ULONG size, ULONG flags, ULONG alignment)
{
    struct ExecIFace *IExec = base->IExec;
    ULONG align = MIN_ALIGNMENT;

    if (!(alignment & (MIN_ALIGNMENT - 1)))
    {
        while (align && (align < alignment))
        {
            align <<= 1;
        }
    }

    if (!align || (size > ~align))
    {
        return NULL;
    }

    UBYTE *block = WarpAllocAligned(base, size + align, flags, align);
    if (!block)
    {
        return NULL;
    }

    struct TaskMemory *memory = (struct TaskMemory *)(block + align) - 1;
    memory->Owner = IExec->FindTask(NULL);
    memory->Block = block;
    memory->Left = FALSE;

    IExec->ObtainSemaphore(&base->MemSem);
    IExec->AddHead((struct List *)&base->MemList, (struct Node *)&memory->Node);
    IExec->ReleaseSemaphore(&base->MemSem);

    return memory + 1;
}

static void TakeBlock(struct WarpBase *base, struct TaskMemory *memory)
{
    base->IExec->Remove((struct Node *)&memory->Node);
    if (memory->Left)
    {
        LeftBlocks--;
    }
}

LONG WarpFreeVec(struct WarpBase *base, APTR address)
{
    struct ExecIFace *IExec = base->IExec;

    if (address)
    {
        struct TaskMemory *memory = (struct TaskMemory *)address - 1;

        IExec->ObtainSemaphore(&base->MemSem);
        TakeBlock(base, memory);
        IExec->ReleaseSemaphore(&base->MemSem);

        IExec->FreeVec(memory->Block);
    }
    return MEMERR_SUCCESS;
}

static void FreeBlocks(struct WarpBase *base, const struct Task *task, BOOL all)
{
    struct ExecIFace *IExec = base->IExec;
    struct MinNode *node, *next;

    IExec->ObtainSemaphore(&base->MemSem);
    for (node = base->MemList.mlh_Head; (next = node->mln_Succ); node = next)
    {
        struct TaskMemory *memory = (struct TaskMemory *)node;

        if ((memory->Owner == task) && (all || memory->Left))
        {
            TakeBlock(base, memory);
            IExec->FreeVec(memory->Block);
        }
    }
    IExec->ReleaseSemaphore(&base->MemSem);
}

void WarpFreeTaskMemory(struct WarpBase *base, const struct Task *task)
{
    FreeBlocks(base, task, TRUE);
}

void WarpFreeLeftMemory(struct WarpBase *base, const struct Task *task)
{
    if (LeftBlocks)
    {
        FreeBlocks(base, task, FALSE);
    }
}

void WarpGiveTaskMemory(struct WarpBase *base, const struct Task *from, struct Task *to)
{
    struct ExecIFace *IExec = base->IExec;
    struct MinNode *node;

    IExec->ObtainSemaphore(&base->MemSem);
    for (node = base->MemList.mlh_Head; node->mln_Succ; node = node->mln_Succ)
    {
        struct TaskMemory *memory = (struct TaskMemory *)node;

        if (memory->Owner == from)
        {
            memory->Owner = to;
        }
    }
    IExec->ReleaseSemaphore(&base->MemSem);
}

void WarpFreeAllMem(struct WarpBase *base)
{
    struct ExecIFace *IExec = base->IExec;
    struct Task *self = IExec->FindTask(NULL);
    struct MinNode *node;

    WarpFreeLeftMemory(base, self);

    IExec->ObtainSemaphore(&base->MemSem);
    for (node = base->MemList.mlh_Head; node->mln_Succ; node = node->mln_Succ)
    {
        struct TaskMemory *memory = (struct TaskMemory *)node;

        if (memory->Owner == self)
        {
            memory->Left = TRUE;
            LeftBlocks++;
        }
    }
    IExec->ReleaseSemaphore(&base->MemSem);
}

void WarpCopyMem(struct WarpBase *base, CONST_APTR source, APTR dest, ULONG size)
{
    base->IUtility->MoveMem(source, dest, size);
}

APTR WarpCreatePool(struct WarpBase *base, ULONG flags, ULONG puddleSize, ULONG threshold)
{
    return base->IExec->CreatePool(flags & (MEMF_CLEAR | MEMF_CHIP | MEMF_REVERSE), puddleSize, threshold);
}

void WarpDeletePool(struct WarpBase *base, APTR pool)
{
    base->IExec->DeletePool(pool);
}

APTR WarpAllocPooled(struct WarpBase *base, APTR pool, ULONG size)
{
    return (pool && size) ? base->IExec->AllocPooled(pool, size) : NULL;
}

void WarpFreePooled(struct WarpBase *base, APTR pool, APTR memory, ULONG size)
{
    if (pool && memory)
    {
        base->IExec->FreePooled(pool, memory, size);
    }
}
