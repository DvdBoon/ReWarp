#include <stdio.h>
#include <string.h>

#include <exec/exec.h>
#include <dos/dos.h>
#include <utility/tagitem.h>
#include <proto/exec.h>
#include <proto/dos.h>

#define ROUNDS              20

#define TASKATTR_CODE       0x80100000
#define TASKATTR_NAME       0x80100002
#define TASKATTR_STACKSIZE  0x80100004
#define TASKATTR_R3         0x80100006
#define TASKATTR_R4         0x80100007
#define TASKATTR_EXITCODE   0x80100001
#define TASKATTR_NICE       0x80100012
#define TASKATTR_NOTIFYMSG  0x80100015

#define LVO(base, offset) (*(APTR *)((UBYTE *)(base) + (offset) + 2))

#define CreateTaskPPC(tags) (((APTR (*)(struct Library *, struct TagItem *))LVO(WarpBase, -336))(WarpBase, tags))
#define DeleteTaskPPC(task) (((void (*)(struct Library *, APTR))LVO(WarpBase, -342))(WarpBase, task))
#define FindTaskPPC(name)   (((APTR (*)(struct Library *, CONST_STRPTR))LVO(WarpBase, -348))(WarpBase, name))

#define SignalPPC(task, signals) \
    (((void (*)(struct Library *, APTR, ULONG))LVO(WarpBase, -486))(WarpBase, task, signals))
#define WaitPPC(signals)    (((ULONG (*)(struct Library *, ULONG))LVO(WarpBase, -492))(WarpBase, signals))
#define LockTaskList()      (((struct TaskPtr *(*)(struct Library *))LVO(WarpBase, -564))(WarpBase))
#define UnLockTaskList()    (((void (*)(struct Library *))LVO(WarpBase, -570))(WarpBase))
#define FindTaskByID(id)    (((APTR (*)(struct Library *, ULONG))LVO(WarpBase, -738))(WarpBase, id))
#define SetNiceValue(task, nice) \
    (((LONG (*)(struct Library *, APTR, LONG))LVO(WarpBase, -744))(WarpBase, task, nice))

#define TASK_ID(task)       (*(ULONG *)((UBYTE *)(task) + 208))

#pragma pack(2)
struct TaskPtr
{
    struct Node Node;
    APTR        Task;
};
#pragma pack()

static struct Library *WarpBase;
static struct MsgPort *port;
static struct Message notify;
static int failed;

static volatile ULONG ran, sum, afterDelete;

static void Child(ULONG value, ULONG factor)
{
    sum += value * factor;
    ran++;
}

static void ChildDeletesItself(void)
{
    ran++;
    DeleteTaskPPC(NULL);
    afterDelete++;
}

static void ChildWaits(void)
{
    ran++;
    for (;;)
    {
        IExec->Wait(0);
    }
}

static volatile ULONG exitValue, childSignals;

static ULONG ChildWaitsForSignal(void)
{
    ran++;
    childSignals = WaitPPC(SIGBREAKF_CTRL_E);
    return 1234;
}

static void ExitCode(ULONG value)
{
    exitValue = value;
}

static void Check(const char *name, int good)
{
    printf("%-36s %s\n", name, good ? "ok" : "FAILED");
    if (!good)
    {
        failed++;
    }
}

static APTR Start(APTR code, CONST_STRPTR name, ULONG r3, ULONG r4)
{
    struct TagItem tags[] =
    {
        { TASKATTR_CODE,      (ULONG)code },
        { TASKATTR_NAME,      (ULONG)name },
        { TASKATTR_STACKSIZE, 65536 },
        { TASKATTR_R3,        r3 },
        { TASKATTR_R4,        r4 },
        { TASKATTR_NOTIFYMSG, (ULONG)&notify },
        { TAG_DONE,           0 }
    };

    memset(&notify, 0, sizeof(notify));
    notify.mn_ReplyPort = port;
    notify.mn_Length = sizeof(notify);

    return CreateTaskPPC(tags);
}

static int WaitForEnd(void)
{
    for (int i = 0; i < 125; i++)
    {
        if (IExec->GetMsg(port) == &notify)
        {
            return 1;
        }
        IDOS->Delay(2);
    }
    return 0;
}

static void StopIfLost(int ended)
{
    if (!ended)
    {
        printf("No notify message came. Stopping here; %d test(s) FAILED.\n", failed);
        printf("The port and the library stay open, because the task may still run.\n");
    }
}

static int InTaskList(APTR task)
{
    int found = 0;

    for (struct TaskPtr *entry = LockTaskList(); entry->Node.ln_Succ; entry = (struct TaskPtr *)entry->Node.ln_Succ)
    {
        if (entry->Task == task)
        {
            found++;
        }
    }
    UnLockTaskList();
    return found;
}

static int TestDetails(void)
{
    struct TagItem tags[] =
    {
        { TASKATTR_CODE,      (ULONG)ChildWaitsForSignal },
        { TASKATTR_EXITCODE,  (ULONG)ExitCode },
        { TASKATTR_NAME,      (ULONG)"ReWarpInfo" },
        { TASKATTR_NICE,      5 },
        { TASKATTR_NOTIFYMSG, (ULONG)&notify },
        { TAG_DONE,           0 }
    };

    memset(&notify, 0, sizeof(notify));
    notify.mn_ReplyPort = port;
    notify.mn_Length = sizeof(notify);
    ran = 0;

    APTR task = CreateTaskPPC(tags);
    for (int i = 0; task && !ran && (i < 125); i++)
    {
        IDOS->Delay(2);
    }
    Check("Task for signal test runs", task && ran);
    if (!task)
    {
        return 1;
    }

    ULONG id = TASK_ID(task);
    Check("LockTaskList shows the task once", InTaskList(task) == 1);
    Check("FindTaskByID", id && (FindTaskByID(id) == task));
    Check("SetNiceValue", (SetNiceValue(task, -3) == 5) && (SetNiceValue(task, 0) == -3));
    SignalPPC(task, SIGBREAKF_CTRL_E);
    int ended = WaitForEnd();
    Check("SignalPPC ends the task", ended && (childSignals == SIGBREAKF_CTRL_E));
    Check("Exit code ran with the result", exitValue == 1234);
    if (!ended)
    {
        StopIfLost(0);
        return 0;
    }
    Check("The task is gone from both lists", !InTaskList(task) && !FindTaskByID(id));
    return 1;
}

static int RunTests(int deleteRunning)
{
    ULONG expected = 0, lost = 0, left = 0, notStarted = 0;

    for (ULONG i = 1; i <= ROUNDS; i++)
    {
        if (!Start(Child, "ReWarpTest", i, 3))
        {
            notStarted++;
            continue;
        }
        expected += i * 3;
        if (!WaitForEnd())
        {
            lost++;
            break;
        }
        if (FindTaskPPC("ReWarpTest"))
        {
            left++;
        }
    }

    Check("All tasks could be created", !notStarted);
    Check("Every task sent its notify message", !lost);
    if (lost)
    {
        StopIfLost(0);
        return 0;
    }
    Check("Every task ran once", ran == ROUNDS);
    Check("R3 and R4 reached the task", sum == expected);
    Check("No ended task is left in the list", !left);

    APTR task = Start(Child, "ReWarpTest", 1, 1);
    int ended = task && WaitForEnd();
    Check("Task for delete after end", ended);
    if (!task)
    {
        return 1;
    }
    if (!ended)
    {
        StopIfLost(0);
        return 0;
    }
    DeleteTaskPPC(task);
    Check("Delete after the task has ended", !FindTaskPPC("ReWarpTest"));

    ran = 0;
    task = Start(ChildDeletesItself, "ReWarpSelf", 0, 0);
    ended = task && WaitForEnd();
    Check("Task that deletes itself", ended && (ran == 1) && !afterDelete && !FindTaskPPC("ReWarpSelf"));
    if (task && !ended)
    {
        StopIfLost(0);
        return 0;
    }

    if (!TestDetails())
    {
        return 0;
    }

    if (deleteRunning)
    {
        printf("Now deleting a task that is still running...\n");
        fflush(stdout);
        ran = 0;
        task = Start(ChildWaits, "ReWarpWait", 0, 0);
        for (int i = 0; task && !ran && (i < 125); i++)
        {
            IDOS->Delay(2);
        }
        Check("The waiting task runs", task && ran);
        if (task)
        {
            Check("It is in the list", FindTaskPPC("ReWarpWait") == task);
            DeleteTaskPPC(task);
            ended = WaitForEnd();
            Check("Delete of a running task", ended && !FindTaskPPC("ReWarpWait"));
            if (!ended)
            {
                StopIfLost(0);
                return 0;
            }
        }
    }
    return 1;
}

int main(int argc, char **argv)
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

    port = IExec->AllocSysObjectTags(ASOT_PORT, TAG_DONE);
    if (!port)
    {
        printf("Could not create a message port\n");
        IExec->CloseLibrary(WarpBase);
        return 20;
    }

    UWORD before = WarpBase->lib_OpenCnt;
    if (!RunTests((argc > 1) && !strcmp(argv[1], "DELETE")))
    {
        return 20;
    }
    Check("The library's open count is back", WarpBase->lib_OpenCnt == before);

    IExec->FreeSysObject(ASOT_PORT, port);
    IExec->CloseLibrary(WarpBase);

    if (failed)
    {
        printf("%d test(s) FAILED\n", failed);
        return 10;
    }
    printf("All tests passed\n");
    return 0;
}
