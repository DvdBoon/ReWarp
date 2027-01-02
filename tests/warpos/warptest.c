#include <stdio.h>
#include <string.h>

#include <exec/types.h>
#include <exec/memory.h>
#include <exec/ports.h>
#include <exec/libraries.h>
#include <proto/exec.h>
#include <proto/dos.h>

struct PPCArgs
{
    APTR PP_Code;
    LONG PP_Offset;
    ULONG PP_Flags;
    APTR PP_Stack;
    ULONG PP_StackSize;
    ULONG PP_Regs[15];
    ULONG PP_FRegs[8][2];
};

struct TestMsg
{
    struct Message msg;
    ULONG body[4];
};

LONG CallRunPPC(__reg("a6") struct Library *, __reg("a0") struct PPCArgs *) = "\tjsr\t-30(a6)";
LONG CallWaitForPPC(__reg("a6") struct Library *, __reg("a0") struct PPCArgs *) = "\tjsr\t-36(a6)";
APTR CallAllocVec32(__reg("a6") struct Library *, __reg("d0") ULONG, __reg("d1") ULONG) = "\tjsr\t-54(a6)";
void CallFreeVec32(__reg("a6") struct Library *, __reg("a1") APTR) = "\tjsr\t-60(a6)";
struct TestMsg *CallAllocXMsg(__reg("a6") struct Library *, __reg("d0") ULONG, __reg("a0") struct MsgPort *) = "\tjsr\t-72(a6)";
void CallFreeXMsg(__reg("a6") struct Library *, __reg("a0") struct TestMsg *) = "\tjsr\t-78(a6)";
void CallPutXMsg(__reg("a6") struct Library *, __reg("a0") APTR, __reg("a1") struct TestMsg *) = "\tjsr\t-84(a6)";

#define PPF_ASYNC       1
#define PPF_LINEAR      2
#define PPERR_ASYNCERR  1
#define PPERR_WAITERR   2

#define LVOCreateMsgPortPPC -600
#define LVODeleteMsgPortPPC -606

extern ULONG PPCSum[], PPCFloat[], PPCMemory[], PPCCallback[], PPCReceive[], PPCTenArgs[], PPCAsync[], PPCAsync68K[];

static struct Library *WarpBase;
static struct PPCArgs *args;
static struct PPCArgs *args68K;
static int failed;

static void Check(const char *name, int good)
{
    printf("%-44s %s\n", name, good ? "ok" : "FAILED");
    fflush(stdout);
    if (!good)
    {
        failed++;
    }
}

static int Run(APTR code, LONG offset, ULONG r3, ULONG r4)
{
    args->PP_Code = code;
    args->PP_Offset = offset;
    args->PP_Flags = 0;
    args->PP_Stack = NULL;
    args->PP_StackSize = 0;
    args->PP_Regs[0] = r3;
    args->PP_Regs[1] = r4;
    return CallRunPPC(WarpBase, args) == 0;
}

static ULONG Function68K(__reg("d0") ULONG a, __reg("d1") ULONG b)
{
    return a * 3 + b;
}

static ULONG Stack68K(ULONG a, ULONG b, ULONG c)
{
    return a + 2 * b + 3 * c;
}

static ULONG Wait68K(__reg("a0") volatile ULONG *shared)
{
    int i;

    shared[0] = 1;
    for (i = 0; !shared[1] && (i < 250); i++)
    {
        Delay(1);
    }
    shared[2] = shared[1] + 1;
    return 1234;
}

static void TestMemory(void)
{
    UBYTE *block = CallAllocVec32(WarpBase, 1000, MEMF_PUBLIC | MEMF_CLEAR);
    int clear = 1, i;

    Check("AllocVec32", block != NULL);
    if (!block)
    {
        return;
    }
    for (i = 0; i < 1000; i++)
    {
        if (block[i])
        {
            clear = 0;
        }
    }
    Check("AllocVec32 alignment", !((ULONG)block & 31));
    Check("AllocVec32 MEMF_CLEAR", clear);
    memset(block, 0x55, 1000);
    CallFreeVec32(WarpBase, block);
    CallFreeVec32(WarpBase, NULL);
    Check("FreeVec32", 1);
}

static void TestRunPPC(void)
{
    static ULONG values[] = { 1, 20, 300, 4000, 50000 };
    int good, i;

    good = Run(PPCSum, 0, (ULONG)values, 5);
    Check("RunPPC", good);
    Check("RunPPC integer result", args->PP_Regs[0] == 54321);
    for (i = 0, good = 1; i < 5; i++)
    {
        good = good && (values[i] & 0x80000000UL);
    }
    Check("PPC writes to 68k memory", good && (values[4] == ~50000UL));

    memset(args->PP_FRegs, 0, sizeof(args->PP_FRegs));
    args->PP_FRegs[0][0] = 0x3ff80000;
    args->PP_FRegs[1][0] = 0x40100000;
    args->PP_FRegs[2][0] = 0x3fd00000;
    good = Run(PPCFloat, 0, 0, 0);
    Check("RunPPC floating point result", good && (args->PP_FRegs[0][0] == 0x40190000) && !args->PP_FRegs[0][1]);

    good = Run(PPCMemory, 0, (ULONG)WarpBase, 4096);
    Check("AllocVecPPC and FreeVecPPC from PPC code", good && (args->PP_Regs[0] == 0));

    memset(args68K, 0, sizeof(*args68K));
    args68K->PP_Code = (APTR)Function68K;
    args68K->PP_Regs[0] = 100;
    args68K->PP_Regs[1] = 7;
    good = Run(PPCCallback, 0, (ULONG)WarpBase, (ULONG)args68K);
    Check("Run68K from PPC code", good && (args->PP_Regs[0] == 0));
    Check("Run68K result", args68K->PP_Regs[0] == 307);
}

static void TestStack(void)
{
    static ULONG stack[] = { 0, 0, 0, 0, 0, 0, 0, 0, 9, 10 };
    int i;

    memset(args, 0, sizeof(*args));
    args->PP_Code = PPCTenArgs;
    args->PP_Flags = PPF_LINEAR;
    args->PP_Stack = stack;
    args->PP_StackSize = sizeof(stack);
    for (i = 0; i < 8; i++)
    {
        args->PP_Regs[i] = i + 1;
    }
    Check("RunPPC with arguments on the stack", (CallRunPPC(WarpBase, args) == 0) && (args->PP_Regs[0] == 385));
}

static void TestAsync(void)
{
    static volatile ULONG shared[3];
    LONG result;
    int i;

    Check("WaitForPPC without a call", CallWaitForPPC(WarpBase, args) == PPERR_WAITERR);

    memset(args, 0, sizeof(*args));
    args->PP_Code = PPCAsync;
    args->PP_Flags = PPF_ASYNC;
    args->PP_Regs[0] = (ULONG)WarpBase;
    args->PP_Regs[1] = (ULONG)shared;
    result = CallRunPPC(WarpBase, args);
    Check("RunPPC asynchronous", result == 0);
    if (result)
    {
        return;
    }
    for (i = 0; !shared[0] && (i < 100); i++)
    {
        Delay(1);
    }
    Check("PPC code runs beside the 68k code", shared[0] && !shared[2]);

    memset(args68K, 0, sizeof(*args68K));
    args68K->PP_Code = PPCSum;
    Check("Second RunPPC is refused", CallRunPPC(WarpBase, args68K) == PPERR_ASYNCERR);

    shared[1] = 41;
    Check("WaitForPPC", CallWaitForPPC(WarpBase, args) == 0);
    Check("WaitForPPC result", (args->PP_Regs[0] == 4711) && (shared[2] == 42));
    Check("WaitForPPC only once", CallWaitForPPC(WarpBase, args) == PPERR_WAITERR);
    Check("RunPPC works again", Run(PPCSum, 0, (ULONG)shared, 0) && (args->PP_Regs[0] == 0));
}

static void TestRun68K(void)
{
    static ULONG stack[6 + 200] = { 0, 0, 0, 0, 0, 0, 100, 20, 3 };
    static volatile ULONG shared[3];
    static const char *const names[] =
    {
        "WaitFor68K without a call",
        "Run68K asynchronous",
        "68k code runs beside the PPC code",
        "Second Run68K is refused",
        "WaitFor68K",
        "WaitFor68K result",
        "WaitFor68K only once"
    };
    ULONG result;
    int good, i;

    memset(args68K, 0, sizeof(*args68K));
    args68K->PP_Code = (APTR)Stack68K;
    args68K->PP_Stack = stack;
    args68K->PP_StackSize = 12;
    for (i = 1; i < 15; i++)
    {
        args68K->PP_Regs[i] = i * 0x01010101UL;
    }
    good = Run(PPCCallback, 0, (ULONG)WarpBase, (ULONG)args68K) && (args->PP_Regs[0] == 0);
    Check("Run68K with arguments on the stack", good && (args68K->PP_Regs[0] == 149));
    for (i = 2; i < 15; i++)
    {
        good = good && ((i == 8) || (i == 9) || (args68K->PP_Regs[i] == i * 0x01010101UL));
    }
    Check("Run68K keeps the other registers", good);

    args68K->PP_StackSize = 800;
    good = Run(PPCCallback, 0, (ULONG)WarpBase, (ULONG)args68K) && (args->PP_Regs[0] == 0);
    Check("Run68K with a large stack area", good && (args68K->PP_Regs[0] == 149));

    memset(args68K, 0, sizeof(*args68K));
    args68K->PP_Code = (APTR)Wait68K;
    args68K->PP_Flags = PPF_ASYNC;
    args68K->PP_Regs[8] = (ULONG)shared;
    good = Run(PPCAsync68K, 0, (ULONG)WarpBase, (ULONG)args68K);
    result = args->PP_Regs[0];
    for (i = 0; i < 7; i++)
    {
        Check(names[i], good && !(result & (1UL << i)));
    }
}

static void TestMessages(void)
{
    struct MsgPort *port = CreateMsgPort();
    struct TestMsg *msg, *reply;
    APTR portPPC = NULL;

    if (!port)
    {
        Check("CreateMsgPort", 0);
        return;
    }
    msg = CallAllocXMsg(WarpBase, sizeof(msg->body), port);
    Check("AllocXMsg", msg != NULL);
    if (msg)
    {
        Check("AllocXMsg alignment", !((ULONG)msg & 31));
        Check("AllocXMsg length", msg->msg.mn_Length == 64);
        Check("AllocXMsg reply port", msg->msg.mn_ReplyPort == port);

        if (Run(WarpBase, LVOCreateMsgPortPPC, (ULONG)WarpBase, 0))
        {
            portPPC = (APTR)args->PP_Regs[0];
        }
        Check("CreateMsgPortPPC through RunPPC", portPPC != NULL);
        if (portPPC)
        {
            int good;

            msg->body[0] = 41;
            CallPutXMsg(WarpBase, portPPC, msg);
            good = Run(PPCReceive, 0, (ULONG)WarpBase, (ULONG)portPPC);
            Check("PutXMsg arrives on the PPC side", good && (args->PP_Regs[0] != 0));
            Check("PutXMsg message type", args->PP_Regs[0] == 102);
            if (args->PP_Regs[0])
            {
                WaitPort(port);
                reply = (struct TestMsg *)GetMsg(port);
                Check("Reply from the PPC side", (reply == msg) && (msg->body[1] == 42));
            }
            Check("DeleteMsgPortPPC through RunPPC", Run(WarpBase, LVODeleteMsgPortPPC, (ULONG)WarpBase, (ULONG)portPPC));
        }
        CallFreeXMsg(WarpBase, msg);
        Check("FreeXMsg", 1);
    }
    DeleteMsgPort(port);
}

int main(void)
{
    static UBYTE space[2 * sizeof(struct PPCArgs) + 64];

    args = (struct PPCArgs *)(((ULONG)space + 31) & ~31UL);
    args68K = (struct PPCArgs *)(((ULONG)args + sizeof(struct PPCArgs) + 31) & ~31UL);

    WarpBase = OpenLibrary("powerpc.library", 15);
    if (!WarpBase)
    {
        printf("Could not open powerpc.library 15\n");
        return 20;
    }
    printf("powerpc.library %u.%u\n", WarpBase->lib_Version, WarpBase->lib_Revision);
    fflush(stdout);

    TestMemory();
    TestRunPPC();
    TestStack();
    TestAsync();
    TestRun68K();
    TestMessages();

    CloseLibrary(WarpBase);
    printf(failed ? "%d test(s) FAILED\n" : "All tests passed\n", failed);
    return failed ? 10 : 0;
}
