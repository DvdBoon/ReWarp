#ifndef RUNPPC_H
#define RUNPPC_H

#include "warpbase.h"

#define PPF_ASYNC       1
#define PPF_LINEAR      2
#define PPF_THROW       4

#define PPERR_SUCCESS   0
#define PPERR_ASYNCERR  1
#define PPERR_WAITERR   2
#define PPERR_MISCERR   3

#pragma pack(2)

struct PPCArgs
{
    APTR    Code;
    LONG    Offset;
    ULONG   Flags;
    APTR    Stack;
    ULONG   StackSize;
    ULONG   Regs[15];
    ULONG   FRegs[16];
};

#pragma pack()

_Static_assert(sizeof(struct PPCArgs) == 144, "PPCArgs size");

struct AsyncCall
{
    struct MinNode   Node;
    struct Task     *Caller;
    APTR             StackCopy;
    volatile BOOL    Done;
    BYTE             Signal;
    struct PPCArgs   Result;
};

void WarpRunCode(struct WarpBase *base, struct PPCArgs *args);
BOOL WarpStartAsync(struct WarpBase *base, struct AsyncCall *call, const struct PPCArgs *args);
void WarpAsyncDone(struct WarpBase *base, struct AsyncCall *call, const struct PPCArgs *result);

#endif
