#ifndef RUNPPC_H
#define RUNPPC_H

#include "warpbase.h"

#define PPF_ASYNC       1
#define PPF_LINEAR      2
#define PPF_THROW       4

#define ARGS_OFFSET_68K 24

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

enum AsyncSide
{
    SIDE_PPC,
    SIDE_68K
};

struct AsyncCall
{
    struct MinNode   Node;
    enum AsyncSide   Side;
    struct Task     *Caller;
    APTR             StackCopy;
    volatile BOOL    Done;
    BYTE             Signal;
    struct PPCArgs   Result;
};

void WarpRunCode(struct WarpBase *base, struct PPCArgs *args);
BOOL WarpStartAsync(struct WarpBase *base, struct AsyncCall *call, const struct PPCArgs *args);
struct AsyncCall *WarpFindAsync(struct WarpBase *base, enum AsyncSide side);
LONG WarpCallAsync(struct WarpBase *base, enum AsyncSide side, const struct PPCArgs *args);
LONG WarpWaitAsync(struct WarpBase *base, enum AsyncSide side, struct PPCArgs *args);
LONG WarpRunCode68K(struct WarpBase *base, struct PPCArgs *args);
void WarpAbandonCalls(struct WarpBase *base, const struct Task *caller);
void WarpFreeDoneCalls(struct WarpBase *base);
void WarpAsyncDone(struct WarpBase *base, struct AsyncCall *call, const struct PPCArgs *result);

#endif
