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
    ULONG           Pad[4];
};

_Static_assert(sizeof(struct TaskMemory) == MIN_ALIGNMENT, "TaskMemory size");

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

    IExec->ObtainSemaphore(&base->MemSem);
    IExec->AddHead((struct List *)&base->MemList, (struct Node *)&memory->Node);
    IExec->ReleaseSemaphore(&base->MemSem);

    return memory + 1;
}

LONG WarpFreeVec(struct WarpBase *base, APTR address)
{
    struct ExecIFace *IExec = base->IExec;

    if (address)
    {
        struct TaskMemory *memory = (struct TaskMemory *)address - 1;

        IExec->ObtainSemaphore(&base->MemSem);
        IExec->Remove((struct Node *)&memory->Node);
        IExec->ReleaseSemaphore(&base->MemSem);

        IExec->FreeVec(memory->Block);
    }
    return MEMERR_SUCCESS;
}

void WarpFreeTaskMemory(struct WarpBase *base, struct Task *task)
{
    struct ExecIFace *IExec = base->IExec;
    struct MinNode *node, *next;

    IExec->ObtainSemaphore(&base->MemSem);
    for (node = base->MemList.mlh_Head; (next = node->mln_Succ); node = next)
    {
        struct TaskMemory *memory = (struct TaskMemory *)node;

        if (memory->Owner == task)
        {
            IExec->Remove((struct Node *)node);
            IExec->FreeVec(memory->Block);
        }
    }
    IExec->ReleaseSemaphore(&base->MemSem);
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
    WarpFreeTaskMemory(base, base->IExec->FindTask(NULL));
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
