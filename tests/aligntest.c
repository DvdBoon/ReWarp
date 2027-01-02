#include <stdio.h>
#include <string.h>

#include <exec/exec.h>
#include <exec/exectags.h>
#include <dos/dos.h>
#include <expansion/expansion.h>
#include <utility/tagitem.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/expansion.h>

#define TASKATTR_CODE       0x80100000
#define TASKATTR_NAME       0x80100002
#define TASKATTR_NOTIFYMSG  0x80100015

#define HINFO_ALEXC_LOW     0x80103001

#define PAGE_SIZE           4096
#define OFFSETS             72
#define LINE_TEST_SIZE      512
#define SECONDS_TO_WAIT     15
#define SECONDS_TO_KILL     120

#define LVO(base, offset) (*(APTR *)((UBYTE *)(base) + (offset) + 2))

#define CreateTaskPPC(tags) (((APTR (*)(struct Library *, struct TagItem *))LVO(WarpBase, -336))(WarpBase, tags))
#define GetHALInfo(tags)    (((void (*)(struct Library *, struct TagItem *))LVO(WarpBase, -726))(WarpBase, tags))

typedef union
{
    uint64  Bits;
    float64 Value;
} Double;

typedef union
{
    ULONG   Bits;
    float32 Value;
} Single;

struct Access
{
    const char *Name;
    ULONG       Size;
    BOOL        Update;
    ULONG     (*Code)(UBYTE *address, Double *value);
    ULONG       Traps;
    ULONG       Errors;
};

static struct Library *WarpBase;
static struct MsgPort *port;
static struct Message notify;
static UBYTE *memory;
static const char * volatile current = "start";
static volatile BOOL finished;
static ULONG dcbzSize, dcbzStart, dcbzTraps;

#define LOAD_D(function, code, displacement) \
static ULONG function(UBYTE *address, Double *value) \
{ \
    register float64 result __asm("fr20"); \
    UBYTE *base = address - (displacement); \
    __asm volatile(code " %0," #displacement "(%1)" : "=f"(result), "+b"(base) : : "memory"); \
    value->Value = result; \
    return (ULONG)base; \
}

#define LOAD_X(function, code) \
static ULONG function(UBYTE *address, Double *value) \
{ \
    register float64 result __asm("fr5"); \
    UBYTE *base = address + 24; \
    __asm volatile(code " %0,%1,%2" : "=f"(result), "+b"(base) : "r"(-24) : "memory"); \
    value->Value = result; \
    return (ULONG)base; \
}

#define STORE_D(function, code, displacement) \
static ULONG function(UBYTE *address, Double *value) \
{ \
    register float64 source __asm("fr20") = value->Value; \
    UBYTE *base = address - (displacement); \
    __asm volatile(code " %1," #displacement "(%0)" : "+b"(base) : "f"(source) : "memory"); \
    return (ULONG)base; \
}

#define STORE_X(function, code) \
static ULONG function(UBYTE *address, Double *value) \
{ \
    register float64 source __asm("fr5") = value->Value; \
    UBYTE *base = address + 24; \
    __asm volatile(code " %1,%0,%2" : "+b"(base) : "f"(source), "r"(-24) : "memory"); \
    return (ULONG)base; \
}

LOAD_D(LoadSingle, "lfs", -8)
LOAD_D(LoadSingleUpdate, "lfsu", -8)
LOAD_D(LoadDouble, "lfd", -8)
LOAD_D(LoadDoubleUpdate, "lfdu", -8)
LOAD_X(LoadSingleIndexed, "lfsx")
LOAD_X(LoadSingleUpdateIndexed, "lfsux")
LOAD_X(LoadDoubleIndexed, "lfdx")
LOAD_X(LoadDoubleUpdateIndexed, "lfdux")
STORE_D(StoreSingle, "stfs", -8)
STORE_D(StoreSingleUpdate, "stfsu", -8)
STORE_D(StoreDouble, "stfd", -8)
STORE_D(StoreDoubleUpdate, "stfdu", -8)
STORE_X(StoreSingleIndexed, "stfsx")
STORE_X(StoreSingleUpdateIndexed, "stfsux")
STORE_X(StoreDoubleIndexed, "stfdx")
STORE_X(StoreDoubleUpdateIndexed, "stfdux")
STORE_X(StoreIntegerIndexed, "stfiwx")

#define LOADS   8
#define INTEGER 16

static struct Access accesses[] =
{
    { "lfs",    4, FALSE, LoadSingle,               0, 0 },
    { "lfsu",   4, TRUE,  LoadSingleUpdate,         0, 0 },
    { "lfd",    8, FALSE, LoadDouble,               0, 0 },
    { "lfdu",   8, TRUE,  LoadDoubleUpdate,         0, 0 },
    { "lfsx",   4, FALSE, LoadSingleIndexed,        0, 0 },
    { "lfsux",  4, TRUE,  LoadSingleUpdateIndexed,  0, 0 },
    { "lfdx",   8, FALSE, LoadDoubleIndexed,        0, 0 },
    { "lfdux",  8, TRUE,  LoadDoubleUpdateIndexed,  0, 0 },
    { "stfs",   4, FALSE, StoreSingle,              0, 0 },
    { "stfsu",  4, TRUE,  StoreSingleUpdate,        0, 0 },
    { "stfd",   8, FALSE, StoreDouble,              0, 0 },
    { "stfdu",  8, TRUE,  StoreDoubleUpdate,        0, 0 },
    { "stfsx",  4, FALSE, StoreSingleIndexed,       0, 0 },
    { "stfsux", 4, TRUE,  StoreSingleUpdateIndexed, 0, 0 },
    { "stfdx",  8, FALSE, StoreDoubleIndexed,       0, 0 },
    { "stfdux", 8, TRUE,  StoreDoubleUpdateIndexed, 0, 0 },
    { "stfiwx", 4, FALSE, StoreIntegerIndexed,      0, 0 },
};

#define ACCESSES (sizeof(accesses) / sizeof(accesses[0]))

static const float64 values[] = { 3.25, -1234.5, 0.0, 1.0e-40, -6.5e30 };

#define VALUES (sizeof(values) / sizeof(values[0]))

static ULONG Traps(void)
{
    struct TagItem tags[] = { { HINFO_ALEXC_LOW, 0 }, { TAG_DONE, 0 } };

    GetHALInfo(tags);
    return tags[0].ti_Data;
}

static void PutBytes(UBYTE *address, uint64 bits, ULONG size)
{
    for (ULONG i = 0; i < size; i++)
    {
        address[i] = bits >> (8 * (size - 1 - i));
    }
}

static BOOL SameBytes(const UBYTE *address, uint64 bits, ULONG size)
{
    for (ULONG i = 0; i < size; i++)
    {
        if (address[i] != (UBYTE)(bits >> (8 * (size - 1 - i))))
        {
            return FALSE;
        }
    }
    return (address[-1] == 0xaa) && (address[size] == 0xaa);
}

static BOOL RunAccess(ULONG index, UBYTE *address, float64 number)
{
    struct Access *access = &accesses[index];
    Double value, expected;
    Single single;
    uint64 bits;

    single.Value = number;
    expected.Value = (access->Size == 4) ? (float64)single.Value : number;
    bits = (access->Size == 4) ? single.Bits : expected.Bits;

    memset(address - 64, 0xaa, 192);
    if (index < LOADS)
    {
        PutBytes(address, bits, access->Size);
        value.Bits = 0;
    }
    else if (index == INTEGER)
    {
        value.Bits = 0x1234567800000000ULL | single.Bits;
    }
    else
    {
        value = expected;
    }

    ULONG base = access->Code(address, &value);
    ULONG unchanged = (ULONG)address + (((index >= 4) && (index < LOADS)) || (index >= 12) ? 24 : 8);

    if (base != (access->Update ? (ULONG)address : unchanged))
    {
        return FALSE;
    }
    return (index < LOADS) ? (value.Bits == expected.Bits) : SameBytes(address, bits, access->Size);
}

static void TestDcbz(void)
{
    UBYTE *area = memory + PAGE_SIZE;
    UBYTE *address = area + LINE_TEST_SIZE / 2 + 32;
    ULONG before = Traps();

    memset(area, 0xff, LINE_TEST_SIZE);
    __asm volatile("dcbz 0,%0" : : "r"(address) : "memory");
    dcbzTraps = Traps() - before;

    for (ULONG i = 0; i < LINE_TEST_SIZE; i++)
    {
        if (!area[i])
        {
            if (!dcbzSize++)
            {
                dcbzStart = i;
            }
        }
    }
}

static void Child(void)
{
    for (ULONG index = 0; index < ACCESSES; index++)
    {
        struct Access *access = &accesses[index];
        ULONG before = Traps();

        current = access->Name;
        for (ULONG offset = 0; offset < OFFSETS; offset++)
        {
            for (ULONG i = 0; i < VALUES; i++)
            {
                if (!RunAccess(index, memory + PAGE_SIZE - OFFSETS / 2 + offset, values[i]))
                {
                    access->Errors++;
                }
            }
        }
        access->Traps = Traps() - before;
    }

    current = "dcbz";
    TestDcbz();
    finished = TRUE;
}

static void BadJump(void)
{
    current = "a jump to an address without memory";
    ((void (*)(void))0x0badc0d0)();
}

static BOOL RunTask(APTR code, ULONG seconds)
{
    struct TagItem tags[] =
    {
        { TASKATTR_CODE,      (ULONG)code },
        { TASKATTR_NAME,      (ULONG)"aligntest task" },
        { TASKATTR_NOTIFYMSG, (ULONG)&notify },
        { TAG_DONE,           0 }
    };

    notify.mn_ReplyPort = port;
    notify.mn_Length = sizeof(notify);
    if (!CreateTaskPPC(tags))
    {
        printf("Could not start the PPC task\n");
        return FALSE;
    }

    for (ULONG i = 0; i < seconds * 10; i++)
    {
        if (IExec->GetMsg(port))
        {
            return TRUE;
        }
        IDOS->Delay(TICKS_PER_SECOND / 10);
    }
    return FALSE;
}

static void ShowMachine(void)
{
    CONST_STRPTR cpu = "unknown", revision = "", machine = "unknown";
    ULONG line = 0;
    struct Library *expansion = IExec->OpenLibrary("expansion.library", 52);
    struct ExpansionIFace *IExpansion = NULL;

    if (expansion)
    {
        IExpansion = (struct ExpansionIFace *)IExec->GetInterface(expansion, "main", 1, NULL);
    }
    if (IExpansion)
    {
        IExpansion->GetMachineInfoTags(GMIT_MachineString, &machine, TAG_DONE);
    }
    IExec->GetCPUInfoTags(GCIT_ModelString, &cpu, GCIT_VersionString, &revision,
                          GCIT_CacheLineSize, &line, TAG_DONE);
    printf("powerpc.library %u.%u on %s, %s %s, cache lines of %lu bytes\n\n",
           WarpBase->lib_Version, WarpBase->lib_Revision, machine, cpu, revision, line);

    IExec->DropInterface((struct Interface *)IExpansion);
    IExec->CloseLibrary(expansion);
}

static int ShowResults(void)
{
    ULONG errors = 0, traps = 0;

    printf("%-8s %8s %8s\n", "", "handled", "wrong");
    for (ULONG i = 0; i < ACCESSES; i++)
    {
        printf("%-8s %8lu %8lu\n", accesses[i].Name, accesses[i].Traps, accesses[i].Errors);
        errors += accesses[i].Errors;
        traps += accesses[i].Traps;
    }

    printf("\ndcbz cleared %lu bytes at offset %lu (32 at 288 is what WarpOS programs expect), handled %lu\n",
           dcbzSize, dcbzStart, dcbzTraps);

    if (!traps)
    {
        printf("This CPU did all float accesses itself, so ReWarp's alignment handler was not used.\n");
    }
    printf(errors ? "%lu accesses FAILED\n" : "All float accesses were right\n", errors);
    return errors ? RETURN_ERROR : RETURN_OK;
}

int main(int argc, char **argv)
{
    int result = RETURN_FAIL;

    WarpBase = IExec->OpenLibrary("powerpc.library", 18);
    if (!WarpBase)
    {
        printf("Could not open powerpc.library 18\n");
        return RETURN_FAIL;
    }
    if ((WarpBase->lib_Version != 18) || (WarpBase->lib_Revision < 9))
    {
        printf("This is older than version 18.9. Is the old library still in memory?\n");
        IExec->CloseLibrary(WarpBase);
        return RETURN_FAIL;
    }

    ShowMachine();

    port = IExec->AllocSysObjectTags(ASOT_PORT, TAG_DONE);
    memory = IExec->AllocVecTags(3 * PAGE_SIZE, AVT_Type, MEMF_SHARED, AVT_Alignment, PAGE_SIZE, TAG_DONE);

    if (port && memory)
    {
        BOOL badJump = (argc > 1) && !strcmp(argv[1], "BADJUMP");

        if (badJump)
        {
            printf("A PPC task now makes a wrong jump. The system must report a crash in\n"
                   "\"aligntest task\" and go on working. Kill that task in the crash window\n"
                   "within %d seconds.\n", SECONDS_TO_KILL);
        }
        BOOL ended = RunTask(badJump ? (APTR)BadJump : (APTR)Child,
                             badJump ? SECONDS_TO_KILL : SECONDS_TO_WAIT);
        if (ended && badJump)
        {
            printf("ReWarp cleaned up the killed task: passed\n");
            result = RETURN_OK;
        }
        else if (ended && finished)
        {
            result = ShowResults();
        }
        else
        {
            printf("The PPC task stopped at: %s\n", current);
            printf("Its memory stays allocated. Restart the computer before the next test.\n");
            return RETURN_FAIL;
        }
    }

    IExec->FreeVec(memory);
    IExec->FreeSysObject(ASOT_PORT, port);
    IExec->CloseLibrary(WarpBase);
    return result;
}
