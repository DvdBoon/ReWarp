#include <stdio.h>
#include <string.h>

#include <exec/exec.h>
#include <devices/timer.h>
#include <dos/dostags.h>
#include <utility/tagitem.h>
#include <proto/exec.h>
#include <proto/dos.h>

#define CACHE_DCACHEFLUSH   5
#define CACHE_ICACHEINV     10

#define PPCINFO_CPU         0x80102000
#define PPCINFO_CPUCLOCK    0x80102007

#define LI_R3               0x38600000
#define BLR                 0x4e800020

#define LVO(base, offset) (*(APTR *)((UBYTE *)(base) + (offset) + 2))

#define CALL1(type, offset, a) \
    (((type (*)(struct Library *, ULONG))LVO(WarpBase, offset))(WarpBase, (ULONG)(a)))
#define CALL2(type, offset, a, b) \
    (((type (*)(struct Library *, ULONG, ULONG))LVO(WarpBase, offset))(WarpBase, (ULONG)(a), (ULONG)(b)))
#define CALL3(type, offset, a, b, c) \
    (((type (*)(struct Library *, ULONG, ULONG, ULONG))LVO(WarpBase, offset))(WarpBase, (ULONG)(a), (ULONG)(b), (ULONG)(c)))

#define InsertPPC(l, n, p)      CALL3(void, -402, l, n, p)
#define AddHeadPPC(l, n)        CALL2(void, -408, l, n)
#define AddTailPPC(l, n)        CALL2(void, -414, l, n)
#define RemovePPC(n)            CALL1(void, -420, n)
#define RemHeadPPC(l)           CALL1(struct Node *, -426, l)
#define RemTailPPC(l)           CALL1(struct Node *, -432, l)
#define EnqueuePPC(l, n)        CALL2(void, -438, l, n)
#define FindNamePPC(l, s)       CALL2(struct Node *, -444, l, s)
#define FindTagItemPPC(t, l)    CALL2(struct TagItem *, -450, t, l)
#define GetTagDataPPC(t, d, l)  CALL3(ULONG, -456, t, d, l)
#define NextTagItemPPC(l)       CALL1(struct TagItem *, -462, l)
#define AddTimePPC(d, s)        CALL2(void, -690, d, s)
#define SubTimePPC(d, s)        CALL2(void, -696, d, s)
#define CmpTimePPC(d, s)        CALL2(LONG, -702, d, s)
#define NewListPPC(l)           CALL1(void, -774, l)

#define AllocVecPPC(s, f, a)    CALL3(UBYTE *, -324, s, f, a)
#define FreeVecPPC(m)           CALL1(LONG, -330, m)
#define FreeAllMem()            CALL1(void, -654, 0)
#define CopyMemPPC(s, d, n)     CALL3(void, -660, s, d, n)
#define CreatePoolPPC(f, p, t)  CALL3(APTR, -816, f, p, t)
#define DeletePoolPPC(p)        CALL1(void, -822, p)
#define AllocPooledPPC(p, s)    CALL2(UBYTE *, -828, p, s)
#define FreePooledPPC(p, m, s)  CALL3(void, -834, p, m, s)

#define InitSemaphorePPC(s)             CALL1(LONG, -354, s)
#define FreeSemaphorePPC(s)             CALL1(void, -360, s)
#define AddSemaphorePPC(s)              CALL1(LONG, -366, s)
#define RemSemaphorePPC(s)              CALL1(void, -372, s)
#define ObtainSemaphorePPC(s)           CALL1(void, -378, s)
#define AttemptSemaphorePPC(s)          CALL1(LONG, -384, s)
#define ReleaseSemaphorePPC(s)          CALL1(void, -390, s)
#define FindSemaphorePPC(n)             CALL1(APTR, -396, n)
#define TrySemaphorePPC(s, t)           CALL2(LONG, -750, s, t)
#define ObtainSemaphoreSharedPPC(s)     CALL1(void, -786, s)
#define AttemptSemaphoreSharedPPC(s)    CALL1(LONG, -792, s)
#define ProcurePPC(s, m)                CALL2(void, -798, s, m)
#define VacatePPC(s, m)                 CALL2(void, -804, s, m)
#define AddUniqueSemaphorePPC(s)        CALL1(LONG, -858, s)

#define FindTaskPPC(n)          CALL1(APTR, -348, n)
#define AllocSignalPPC(n)       CALL1(LONG, -468, n)
#define FreeSignalPPC(n)        CALL1(void, -474, n)
#define SetSignalPPC(s, m)      CALL2(ULONG, -480, s, m)
#define SignalPPC(t, s)         CALL2(void, -486, t, s)
#define WaitPPC(s)              CALL1(ULONG, -492, s)
#define Signal68K(t, s)         CALL2(void, -504, t, s)
#define WaitTime(s, t)          CALL2(ULONG, -552, s, t)

#define SetCache(f, a, n)       CALL3(void, -510, f, a, n)
#define GetInfo(t)              CALL1(void, -594, t)

#define CreateMsgPortPPC()      CALL1(struct MsgPort *, -600, 0)
#define DeleteMsgPortPPC(p)     CALL1(void, -606, p)
#define AddPortPPC(p)           CALL1(void, -612, p)
#define RemPortPPC(p)           CALL1(void, -618, p)
#define FindPortPPC(n)          CALL1(struct MsgPort *, -624, n)
#define WaitPortPPC(p)          CALL1(struct Message *, -630, p)
#define PutMsgPPC(p, m)         CALL2(void, -636, p, m)
#define GetMsgPPC(p)            CALL1(struct Message *, -642, p)
#define ReplyMsgPPC(m)          CALL1(void, -648, m)
#define AllocXMsgPPC(s, p)      CALL2(struct Message *, -666, s, p)
#define FreeXMsgPPC(m)          CALL1(void, -672, m)
#define PutXMsgPPC(p, m)        CALL2(void, -678, p, m)
#define SetReplyPortPPC(m, p)   CALL2(struct MsgPort *, -708, m, p)
#define PutPublicMsgPPC(n, m)   CALL2(LONG, -846, n, m)
#define AddUniquePortPPC(p)     CALL1(LONG, -852, p)

#define NT_XMSGPPC              103

static struct Library *WarpBase;
static int failed;

static void Check(const char *name, int good)
{
    printf("%-14s %s\n", name, good ? "ok" : "FAILED");
    if (!good)
    {
        failed++;
    }
}

static void TestListsAndTime(void)
{
    struct List list;
    struct Node a = { 0 }, b = { 0 }, c = { 0 };
    a.ln_Name = (STRPTR)"a"; a.ln_Pri = 5;
    b.ln_Name = (STRPTR)"b"; b.ln_Pri = 0;
    c.ln_Name = (STRPTR)"c"; c.ln_Pri = 3;

    NewListPPC(&list);
    Check("NewList", (list.lh_Head == (struct Node *)&list.lh_Tail) && !list.lh_Tail
          && (list.lh_TailPred == (struct Node *)&list.lh_Head));

    AddHeadPPC(&list, &a);
    Check("AddHead", (list.lh_Head == &a) && (list.lh_TailPred == &a));

    AddTailPPC(&list, &b);
    Check("AddTail", (list.lh_TailPred == &b) && (a.ln_Succ == &b));

    InsertPPC(&list, &c, &a);
    Check("Insert", (a.ln_Succ == &c) && (c.ln_Succ == &b) && (b.ln_Pred == &c));

    Check("FindName", (FindNamePPC(&list, "c") == &c) && !FindNamePPC(&list, "x"));

    RemovePPC(&c);
    Check("Remove", (a.ln_Succ == &b) && (b.ln_Pred == &a));

    EnqueuePPC(&list, &c);
    Check("Enqueue", (a.ln_Succ == &c) && (c.ln_Succ == &b));

    Check("RemHead", (RemHeadPPC(&list) == &a) && (list.lh_Head == &c));
    Check("RemTail", (RemTailPPC(&list) == &b) && (RemTailPPC(&list) == &c) && !RemTailPPC(&list));

    struct TagItem tags[] =
    {
        { TAG_USER + 1, 11 }, { TAG_IGNORE, 0 }, { TAG_USER + 2, 22 }, { TAG_DONE, 0 }
    };
    struct TagItem *next = tags;

    Check("FindTagItem", (FindTagItemPPC(TAG_USER + 2, tags) == &tags[2])
          && !FindTagItemPPC(TAG_USER + 3, tags));
    Check("GetTagData", (GetTagDataPPC(TAG_USER + 1, 99, tags) == 11)
          && (GetTagDataPPC(TAG_USER + 3, 99, tags) == 99));

    struct TagItem *first = NextTagItemPPC(&next);
    struct TagItem *second = NextTagItemPPC(&next);
    struct TagItem *third = NextTagItemPPC(&next);
    Check("NextTagItem", (first == &tags[0]) && (second == &tags[2]) && !third);

    struct TimeVal t = { 1, 600000 }, s = { 2, 700000 };

    AddTimePPC(&t, &s);
    Check("AddTime", (t.Seconds == 4) && (t.Microseconds == 300000));

    SubTimePPC(&t, &s);
    Check("SubTime", (t.Seconds == 1) && (t.Microseconds == 600000));

    LONG less = CmpTimePPC(&t, &s), more = CmpTimePPC(&s, &t);
    Check("CmpTime", (less > 0) && (more < 0) && !CmpTimePPC(&t, &t));
}

static int IsFilled(const UBYTE *memory, ULONG size, UBYTE value)
{
    while (size--)
    {
        if (*memory++ != value)
        {
            return 0;
        }
    }
    return 1;
}

static void TestMemory(void)
{
    int cleared = 1, aligned = 1, freed = 1;

    for (ULONG align = 0; align <= 4096; align = align ? align * 2 : 1)
    {
        UBYTE *memory = AllocVecPPC(1000, MEMF_CLEAR, align);
        if (!memory)
        {
            aligned = 0;
            break;
        }
        aligned &= !((ULONG)memory & 31) && (!align || !((ULONG)memory & (align - 1)));
        cleared &= IsFilled(memory, 1000, 0);
        memset(memory, 0x55, 1000);
        freed &= !FreeVecPPC(memory);
    }
    Check("AllocVec", aligned && cleared);
    Check("FreeVec", freed && !FreeVecPPC(NULL));

    UBYTE *first = AllocVecPPC(5000, MEMF_ANY, 0), *second = AllocVecPPC(5000, MEMF_CLEAR, 128);
    if (first && second)
    {
        memset(first, 0x33, 5000);
        CopyMemPPC(first + 1, second + 3, 4000);
    }
    Check("CopyMem", first && second && !second[2] && IsFilled(second + 3, 4000, 0x33) && !second[4003]);
    FreeAllMem();
    FreeAllMem();
    Check("FreeAllMem", 1);

    APTR pool = CreatePoolPPC(MEMF_CLEAR, 8192, 4096);
    UBYTE *small = pool ? AllocPooledPPC(pool, 100) : NULL;
    UBYTE *large = pool ? AllocPooledPPC(pool, 6000) : NULL;
    Check("Pools", small && large && IsFilled(small, 100, 0) && IsFilled(large, 6000, 0)
          && !AllocPooledPPC(pool, 0) && !AllocPooledPPC(NULL, 10));
    if (small)
    {
        FreePooledPPC(pool, small, 100);
    }
    if (pool)
    {
        DeletePoolPPC(pool);
    }
}

static struct SignalSemaphore semaphore;
static struct Task *mainTask;
static ULONG readyMask, holdTime;

static LONG Holder(STRPTR args __attribute__((unused)), LONG length __attribute__((unused)), struct ExecBase *sysbase __attribute__((unused)))
{
    IExec->ObtainSemaphore(&semaphore);
    IExec->Signal(mainTask, readyMask);
    IDOS->Delay(holdTime);
    IExec->ReleaseSemaphore(&semaphore);
    IExec->Signal(mainTask, readyMask);
    return 0;
}

static int StartHolder(ULONG ticks)
{
    holdTime = ticks;
    IExec->SetSignal(0, readyMask);
    if (!IDOS->CreateNewProcTags(NP_Entry, Holder, NP_Name, "ReWarp semaphore test", NP_Child, TRUE, TAG_DONE))
    {
        return 0;
    }
    IExec->Wait(readyMask);
    return 1;
}

static LONG Ticks(void)
{
    struct DateStamp now;

    IDOS->DateStamp(&now);
    return (now.ds_Days * 1440 + now.ds_Minute) * 3000 + now.ds_Tick;
}

static void TestSemaphores(void)
{
    static struct SignalSemaphore named, other;

    Check("InitSemaphore", InitSemaphorePPC(&semaphore) == -1);
    ObtainSemaphorePPC(&semaphore);
    Check("Obtain", (semaphore.ss_NestCount == 1) && (semaphore.ss_Owner == mainTask));
    Check("Attempt", (AttemptSemaphorePPC(&semaphore) == -1) && (semaphore.ss_NestCount == 2));
    ReleaseSemaphorePPC(&semaphore);
    ReleaseSemaphorePPC(&semaphore);
    Check("Release", !semaphore.ss_NestCount);

    ObtainSemaphoreSharedPPC(&semaphore);
    Check("Shared", (AttemptSemaphoreSharedPPC(&semaphore) == -1) && (semaphore.ss_NestCount == 2));
    ReleaseSemaphorePPC(&semaphore);
    ReleaseSemaphorePPC(&semaphore);

    Check("Try free", TrySemaphorePPC(&semaphore, 0) == -1);
    ReleaseSemaphorePPC(&semaphore);

    BYTE signal = IExec->AllocSignal(-1);
    readyMask = 1UL << signal;
    if (StartHolder(50))
    {
        LONG start = Ticks();
        LONG attempt = AttemptSemaphorePPC(&semaphore);
        LONG shared = AttemptSemaphoreSharedPPC(&semaphore);
        LONG timedOut = TrySemaphorePPC(&semaphore, 300000);
        LONG waited = Ticks() - start;

        Check("Attempt held", !attempt && !shared);
        printf("             timeout of 15 ticks took %ld\n", (long)waited);
        Check("Try timeout", !timedOut && (waited >= 14) && (waited < 45));

        LONG granted = TrySemaphorePPC(&semaphore, 5000000);
        waited = Ticks() - start;
        printf("             release after 50 ticks seen at %ld\n", (long)waited);
        Check("Try granted", (granted == -1) && (waited < 150) && (semaphore.ss_Owner == mainTask));
        if (granted)
        {
            ReleaseSemaphorePPC(&semaphore);
        }
        IExec->Wait(readyMask);
    }
    else
    {
        Check("Start holder", 0);
    }
    IExec->FreeSignal(signal);

    struct MsgPort *port = CreateMsgPortPPC();
    if (port)
    {
        struct SemaphoreMessage bid;

        memset(&bid, 0, sizeof(bid));
        bid.ssm_Message.mn_ReplyPort = port;
        ProcurePPC(&semaphore, &bid);
        struct Message *reply = WaitPortPPC(port);
        GetMsgPPC(port);
        Check("Procure", (reply == &bid.ssm_Message) && (bid.ssm_Semaphore == &semaphore));
        VacatePPC(&semaphore, &bid);
        Check("Vacate", !semaphore.ss_NestCount);
        DeleteMsgPortPPC(port);
    }
    FreeSemaphorePPC(&semaphore);

    memset(&named, 0, sizeof(named));
    memset(&other, 0, sizeof(other));
    named.ss_Link.ln_Name = other.ss_Link.ln_Name = (STRPTR)"ReWarp test semaphore";
    Check("AddSemaphore", (AddSemaphorePPC(&named) == -1)
          && (FindSemaphorePPC("ReWarp test semaphore") == &named));
    Check("AddUnique", AddUniqueSemaphorePPC(&other) == 0);
    RemSemaphorePPC(&named);
    Check("RemSemaphore", !FindSemaphorePPC("ReWarp test semaphore"));
    Check("AddUnique 2", AddUniqueSemaphorePPC(&other) == -1);
    RemSemaphorePPC(&other);
}

static void TestMessages(void)
{
    struct MsgPort *port = CreateMsgPortPPC(), *reply = CreateMsgPortPPC();

    Check("CreatePort", port && reply);
    if (!port || !reply)
    {
        return;
    }

    port->mp_Node.ln_Name = (STRPTR)"ReWarp test port";
    AddPortPPC(port);
    Check("FindPort", FindPortPPC("ReWarp test port") == port);

    reply->mp_Node.ln_Name = port->mp_Node.ln_Name;
    Check("AddUnique", AddUniquePortPPC(reply) == 0);

    struct Message *message = AllocXMsgPPC(100, reply);
    Check("AllocXMsg", message && !((ULONG)message & 31) && (message->mn_Length == 128)
          && (message->mn_ReplyPort == reply));
    if (message)
    {
        PutXMsgPPC(port, message);
        Check("PutXMsg", (WaitPortPPC(port) == message) && (message->mn_Node.ln_Type == NT_XMSGPPC)
              && (GetMsgPPC(port) == message) && !GetMsgPPC(port));

        ReplyMsgPPC(message);
        Check("ReplyMsg", GetMsgPPC(reply) == message);

        Check("SetReplyPort", (SetReplyPortPPC(message, NULL) == reply) && !message->mn_ReplyPort);

        PutMsgPPC(port, message);
        Check("PutMsg", GetMsgPPC(port) == message);

        Check("PutPublicMsg", (PutPublicMsgPPC("ReWarp test port", message) == -1)
              && (GetMsgPPC(port) == message) && !PutPublicMsgPPC("ReWarp no such port", message));
        FreeXMsgPPC(message);
    }

    RemPortPPC(port);
    Check("RemPort", !FindPortPPC("ReWarp test port"));
    port->mp_Node.ln_Name = reply->mp_Node.ln_Name = NULL;
    DeleteMsgPortPPC(port);
    DeleteMsgPortPPC(reply);
    DeleteMsgPortPPC(NULL);
}

static LONG TicksSince(const struct DateStamp *start)
{
    struct DateStamp now;

    IDOS->DateStamp(&now);
    return ((now.ds_Days - start->ds_Days) * 1440 + now.ds_Minute - start->ds_Minute) * 3000
           + now.ds_Tick - start->ds_Tick;
}

static void TestSignals(void)
{
    struct DateStamp start;
    APTR self = FindTaskPPC(NULL);
    LONG bit = AllocSignalPPC(-1);

    Check("AllocSignal", (bit >= 16) && (bit < 32));
    if (bit < 0)
    {
        return;
    }

    ULONG mask = 1UL << bit;

    SetSignalPPC(0, mask);
    SignalPPC(mainTask, mask);
    Check("Signal 68K", (SetSignalPPC(0, mask) & mask) != 0);
    SignalPPC(self, mask);
    Check("Signal PPC", (SetSignalPPC(0, 0) & mask) != 0);
    Check("Wait", WaitPPC(mask) == mask);
    Check("SetSignal", !(SetSignalPPC(0, 0) & mask));
    Signal68K(self, mask);
    Check("Signal68K", WaitTime(mask, 1000000) == mask);
    Check("WaitTime 0", WaitTime(mask, 0) == 0);

    IDOS->DateStamp(&start);
    ULONG received = WaitTime(mask, 1200000);
    LONG ticks = TicksSince(&start);
    printf("             wait of 60 ticks took %ld\n", ticks);
    Check("WaitTime", !received && (ticks >= 58) && (ticks <= 75));

    FreeSignalPPC(bit);
    Check("FreeSignal", AllocSignalPPC(bit) == bit);
    FreeSignalPPC(bit);
}

static void TestCache(void)
{
    ULONG *code = IExec->AllocVecTags(2 * sizeof(ULONG), AVT_Type, MEMF_EXECUTABLE, TAG_DONE);
    BOOL good = TRUE;

    if (!code)
    {
        Check("SetCache memory", FALSE);
        return;
    }

    code[1] = BLR;
    for (ULONG value = 0; value < 1000; value++)
    {
        code[0] = LI_R3 | value;
        SetCache(CACHE_DCACHEFLUSH, code, 2 * sizeof(ULONG));
        SetCache(CACHE_ICACHEINV, code, 2 * sizeof(ULONG));
        good = good && (((ULONG (*)(void))code)() == value);
    }
    Check("SetCache range", good);

    code[0] = LI_R3 | 1234;
    SetCache(CACHE_DCACHEFLUSH, NULL, 0);
    SetCache(CACHE_ICACHEINV, NULL, 0);
    Check("SetCache all", ((ULONG (*)(void))code)() == 1234);

    IExec->FreeVec(code);
}

static void TestInfo(void)
{
    struct TagItem tags[] =
    {
        { PPCINFO_CPU - 1,  1 },
        { PPCINFO_CPUCLOCK, 0 },
        { TAG_DONE,         0 }
    };

    GetInfo(tags);
    Check("GetInfo low tag", tags[0].ti_Data == 1);
    Check("GetInfo clock", tags[1].ti_Data != 0);
}

int main(void)
{
    WarpBase = IExec->OpenLibrary("powerpc.library", 18);

    if (!WarpBase)
    {
        printf("Could not open powerpc.library 18\n");
        return 20;
    }

    printf("powerpc.library %u.%u\n", WarpBase->lib_Version, WarpBase->lib_Revision);
    if ((WarpBase->lib_Version != 18) || (WarpBase->lib_Revision < 5))
    {
        printf("This is older than version 18.5. Is the old library still in memory?\n");
        IExec->CloseLibrary(WarpBase);
        return 20;
    }

    mainTask = IExec->FindTask(NULL);
    TestListsAndTime();
    TestMemory();
    TestSemaphores();
    TestMessages();
    TestSignals();
    TestCache();
    TestInfo();

    IExec->CloseLibrary(WarpBase);

    printf(failed ? "%d test(s) FAILED\n" : "All tests passed\n", failed);
    return failed ? 10 : 0;
}
