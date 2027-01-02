#ifndef WARPBASE_H
#define WARPBASE_H

#include <stddef.h>

#include <exec/types.h>
#include <exec/libraries.h>
#include <exec/lists.h>
#include <exec/nodes.h>
#include <exec/semaphores.h>
#include <devices/timer.h>
#include <utility/tagitem.h>

#include <interfaces/exec.h>
#include <interfaces/dos.h>
#include <interfaces/timer.h>
#include <interfaces/utility.h>

#pragma pack(2)

struct WarpBase
{
    struct Library          LibNode;
    struct Library         *SysLib;
    struct Library         *DosLib;
    ULONG                   SegList;
    UWORD                   Pad1;
    struct TimerIFace      *ITimer;
    struct UtilityIFace    *IUtility;
    struct Task            *CachedTask;
    ULONG                   MachineFlag;
    ULONG                   LastTaskId;
    ULONG                   Private2;
    struct TimeVal          StartTimeVal;
    ULONG                   SegmentRegs[8];
    struct SignalSemaphore  PortSem;
    struct SignalSemaphore  SemSem;
    struct SignalSemaphore  MemSem;
    UBYTE                   Pad2;
    UBYTE                   CacheFlag;
    struct MinList          MemList;
    struct MinList          TaskList;
    ULONG                   AlignmentExcHigh;
    ULONG                   AlignmentExcLow;
    ULONG                   OldAlignmentExc;
    struct ExecIFace       *IExec;
    struct DOSIFace        *IDOS;
    struct MinList          PseudoTaskList;
    struct SignalSemaphore  TaskSem;
    struct MinList          AsyncList;
    struct MinList          StackList;
};

#pragma pack()

#define WARP_OFFSET(field, offset) \
    _Static_assert(offsetof(struct WarpBase, field) == (offset), "WarpBase." #field)

WARP_OFFSET(SysLib,           34);
WARP_OFFSET(DosLib,           38);
WARP_OFFSET(SegList,          42);
WARP_OFFSET(ITimer,           48);
WARP_OFFSET(IUtility,         52);
WARP_OFFSET(CachedTask,       56);
WARP_OFFSET(MachineFlag,      60);
WARP_OFFSET(LastTaskId,       64);
WARP_OFFSET(StartTimeVal,     72);
WARP_OFFSET(SegmentRegs,      80);
WARP_OFFSET(PortSem,         112);
WARP_OFFSET(SemSem,          158);
WARP_OFFSET(MemSem,          204);
WARP_OFFSET(CacheFlag,       251);
WARP_OFFSET(MemList,         252);
WARP_OFFSET(TaskList,        264);
WARP_OFFSET(AlignmentExcHigh, 276);
WARP_OFFSET(IExec,           288);
WARP_OFFSET(IDOS,            292);
WARP_OFFSET(PseudoTaskList,  296);
WARP_OFFSET(TaskSem,         308);
WARP_OFFSET(AsyncList,       354);
WARP_OFFSET(StackList,       366);
_Static_assert(sizeof(struct WarpBase) == 378, "WarpBase size");

struct Regs68K
{
    ULONG            D0, D1, D2, D3, D4, D5, D6, D7;
    ULONG            A0, A1, A2, A3, A4, A5;
    struct WarpBase *A6;
    ULONG            A7;
};

_Static_assert(offsetof(struct Regs68K, A0) == 32, "Regs68K.A0");
_Static_assert(offsetof(struct Regs68K, A6) == 56, "Regs68K.A6");

extern struct WarpBase *WarpLibBase;

ULONG WarpWaitTime(struct WarpBase *base, ULONG signals, ULONG microseconds);

APTR WarpAllocAligned(struct WarpBase *base, ULONG size, ULONG flags, ULONG alignment);
void WarpFreeTaskMemory(struct WarpBase *base, const struct Task *task);
void WarpFreeLeftMemory(struct WarpBase *base, const struct Task *task);
void WarpGiveTaskMemory(struct WarpBase *base, const struct Task *from, struct Task *to);

struct Task *WarpRealTask(struct Task *task);
void WarpUpdateTaskStack(struct WarpBase *base, struct Task *process);

void WarpRestoreStack(struct WarpBase *base, struct Task *task, const void *frame);
void WarpFreeStacks(struct WarpBase *base, const struct Task *task, const void *frame);

#endif
