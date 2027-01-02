#include <stdio.h>
#include <string.h>

#include <exec/exec.h>
#include <exec/interrupts.h>
#include <dos/dos.h>
#include <dos/dostags.h>
#include <proto/exec.h>
#include <proto/dos.h>

static BOOL useTrap;
static volatile ULONG trapCalls;

static ULONG Trap(struct ExceptionContext *context, struct ExecBase *sysBase, APTR data)
{
    (void)context;
    (void)sysBase;
    (void)data;
    trapCalls++;
    return 0;
}

static int32 Child(STRPTR arguments, int32 length, struct ExecBase *sysBase)
{
    (void)arguments;
    (void)length;
    (void)sysBase;
    if (useTrap)
    {
        IExec->SetTaskTrap(TRAPNUM_INST_SEGMENT_VIOLATION, (APTR)Trap, NULL);
    }
    ((void (*)(void))0x0badc0d0)();
    return 0;
}

int main(int argc, char **argv)
{
    useTrap = (argc > 1) && !strcmp(argv[1], "TRAP");

    printf("This test does not use ReWarp. A child process now makes a wrong jump%s.\n",
           useTrap ? ", with a trap handler that refuses it" : "");

    if (!IDOS->CreateNewProcTags(NP_Entry, Child, NP_Name, "crashtest child", NP_StackSize, 65536,
                                 NP_Child, TRUE, TAG_DONE))
    {
        printf("Could not start the child process\n");
        return RETURN_FAIL;
    }

    IDOS->Delay(5 * TICKS_PER_SECOND);
    printf("The trap handler was called %lu time(s).\n", trapCalls);
    printf("This program now ends. The prompt does not come back before the child is gone.\n"
           "Kill the child the same way as the task of aligntest BADJUMP.\n");
    return RETURN_OK;
}
