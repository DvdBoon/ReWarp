#include <stdio.h>

#include <exec/exec.h>
#include <devices/timer.h>
#include <utility/tagitem.h>
#include <proto/exec.h>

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

static int failed;

static void Check(const char *name, int good)
{
    printf("%-12s %s\n", name, good ? "ok" : "FAILED");
    if (!good)
    {
        failed++;
    }
}

int main(void)
{
    struct Library *WarpBase = IExec->OpenLibrary("powerpc.library", 18);

    if (!WarpBase)
    {
        printf("Could not open powerpc.library 18\n");
        return 20;
    }

    printf("powerpc.library %u.%u\n", WarpBase->lib_Version, WarpBase->lib_Revision);
    if ((WarpBase->lib_Version != 18) || (WarpBase->lib_Revision < 3))
    {
        printf("This is not the second trial build (18.3). Is the old library still in memory?\n");
        IExec->CloseLibrary(WarpBase);
        return 20;
    }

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

    IExec->CloseLibrary(WarpBase);

    printf(failed ? "%d test(s) FAILED\n" : "All tests passed\n", failed);
    return failed ? 10 : 0;
}
