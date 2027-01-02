#include <exec/memory.h>
#include <exec/tasks.h>

#include "warpbase.h"

#define RUN_MAGIC       0x5257524E

#define STACK_ALIGN     32

struct Frame
{
    struct Frame *Back;
    ULONG         Private[25];
    ULONG         Mark;
    struct Frame *Self;
};

_Static_assert(offsetof(struct Frame, Mark) == 104, "Frame.Mark");

struct StackBlock
{
    struct MinNode       Node;
    struct Task         *Owner;
    const struct Frame  *Run;
    APTR                 OldLower;
    APTR                 OldUpper;
    ULONG                Top;
    ULONG                Pad;
};

_Static_assert(sizeof(struct StackBlock) == STACK_ALIGN, "StackBlock size");

static const struct Frame *FindRun(const struct Frame *frame)
{
    while (frame && !((ULONG)frame & 3))
    {
        if ((frame->Mark == RUN_MAGIC) && (frame->Self == frame))
        {
            return frame;
        }
        frame = frame->Back;
    }
    return NULL;
}

static struct StackBlock *NextBlock(struct WarpBase *base, struct StackBlock *block,
                                    const struct Task *task, const void *run)
{
    block = (struct StackBlock *)(block ? block->Node.mln_Succ : base->StackList.mlh_Head);
    while (block->Node.mln_Succ)
    {
        if ((block->Owner == task) && (!run || (block->Run == run)))
        {
            return block;
        }
        block = (struct StackBlock *)block->Node.mln_Succ;
    }
    return NULL;
}

static ULONG MoveFrames(struct ExecIFace *IExec, struct Frame *frame, const struct Frame *run, ULONG oldTop, ULONG newTop)
{
    ULONG offset = newTop - oldTop;
    struct Frame *moved = (struct Frame *)((ULONG)frame + offset);

    IExec->CopyMem(frame, moved, oldTop - (ULONG)frame);

    for (struct Frame *link = moved; link->Back != run; link = link->Back)
    {
        link->Back = (struct Frame *)((ULONG)link->Back + offset);
    }
    return (ULONG)moved;
}

ULONG WarpChangeStack(struct WarpBase *base, ULONG size, struct Frame *frame)
{
    struct ExecIFace *IExec = base->IExec;
    struct Task *self = IExec->FindTask(NULL);

    if (size <= (ULONG)self->tc_SPUpper - (ULONG)self->tc_SPLower)
    {
        return (ULONG)frame;
    }

    const struct Frame *run = FindRun(frame);
    if (!run || (size > ~(ULONG)STACK_ALIGN))
    {
        return 0;
    }

    struct StackBlock *block = WarpAllocAligned(base, size + sizeof(struct StackBlock), MEMF_CLEAR, STACK_ALIGN);
    if (!block)
    {
        return 0;
    }

    IExec->Disable();
    struct StackBlock *last = NextBlock(base, NULL, self, run);
    IExec->Enable();

    ULONG lower = (ULONG)(block + 1);
    ULONG oldTop = last ? last->Top : (ULONG)run;
    ULONG newTop = lower + size;

    newTop -= (newTop - oldTop) & (STACK_ALIGN - 1);
    if (oldTop - (ULONG)frame >= newTop - lower)
    {
        IExec->FreeVec(block);
        return 0;
    }

    block->Owner = self;
    block->Run = run;
    block->OldLower = self->tc_SPLower;
    block->OldUpper = self->tc_SPUpper;
    block->Top = newTop;

    ULONG moved = MoveFrames(IExec, frame, run, oldTop, newTop);

    IExec->Disable();
    IExec->AddHead((struct List *)&base->StackList, (struct Node *)&block->Node);
    self->tc_SPLower = (APTR)lower;
    self->tc_SPUpper = (APTR)(lower + size);
    IExec->Enable();

    WarpUpdateTaskStack(base, self);
    return moved;
}

void WarpRestoreStack(struct WarpBase *base, struct Task *task, const void *frame)
{
    struct StackBlock *block = NULL;

    base->IExec->Disable();
    while ((block = NextBlock(base, block, task, frame)))
    {
        task->tc_SPLower = block->OldLower;
        task->tc_SPUpper = block->OldUpper;
    }
    base->IExec->Enable();
}

void WarpFreeStacks(struct WarpBase *base, const struct Task *task, const void *frame)
{
    struct ExecIFace *IExec = base->IExec;
    struct StackBlock *block;

    do
    {
        IExec->Disable();
        block = NextBlock(base, NULL, task, frame);
        if (block)
        {
            IExec->Remove((struct Node *)&block->Node);
        }
        IExec->Enable();
        IExec->FreeVec(block);
    }
    while (block);
}

void WarpEndRun(struct WarpBase *base, const void *frame)
{
    if (!base->StackList.mlh_Head->mln_Succ)
    {
        return;
    }

    struct Task *self = base->IExec->FindTask(NULL);

    base->IExec->Disable();
    BOOL changed = NextBlock(base, NULL, self, frame) != NULL;
    base->IExec->Enable();

    if (changed)
    {
        WarpRestoreStack(base, self, frame);
        WarpFreeStacks(base, self, frame);
        WarpUpdateTaskStack(base, self);
    }
}
