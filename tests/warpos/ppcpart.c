typedef unsigned long ULONG;
typedef unsigned char UBYTE;
typedef unsigned short UWORD;

struct Base;
struct Msg
{
    UBYTE header[18];
    UWORD length;
    ULONG body[4];
};

ULONG CallRun68K(struct Base *, void *) = "\tlwz\t0,-298(3)\n\tmtlr\t0\n\tblrl";
ULONG CallWaitFor68K(struct Base *, void *) = "\tlwz\t0,-304(3)\n\tmtlr\t0\n\tblrl";
void *CallAllocVecPPC(struct Base *, ULONG, ULONG, ULONG) = "\tlwz\t0,-322(3)\n\tmtlr\t0\n\tblrl";
long CallFreeVecPPC(struct Base *, void *) = "\tlwz\t0,-328(3)\n\tmtlr\t0\n\tblrl";
struct Msg *CallWaitPortPPC(struct Base *, void *) = "\tlwz\t0,-628(3)\n\tmtlr\t0\n\tblrl";
struct Msg *CallGetMsgPPC(struct Base *, void *) = "\tlwz\t0,-640(3)\n\tmtlr\t0\n\tblrl";
void CallReplyMsgPPC(struct Base *, struct Msg *) = "\tlwz\t0,-646(3)\n\tmtlr\t0\n\tblrl";

ULONG CallWaitTime(struct Base *, ULONG, ULONG) = "\tlwz\t0,-550(3)\n\tmtlr\t0\n\tblrl";

ULONG PPCSum(ULONG *values, ULONG count)
{
    ULONG sum = 0;

    while (count--)
    {
        sum += *values;
        *values = ~*values;
        values++;
    }
    return sum;
}

double PPCFloat(double a, double b, double c)
{
    return a * b + c;
}

ULONG PPCMemory(struct Base *base, ULONG size)
{
    ULONG *block = CallAllocVecPPC(base, size, 0x10001, 32);
    ULONG i, result = 0;

    if (!block)
    {
        return 1;
    }
    if ((ULONG)block & 31)
    {
        result |= 2;
    }
    for (i = 0; i < size / 4; i++)
    {
        if (block[i])
        {
            result |= 4;
        }
        block[i] = i;
    }
    if (CallFreeVecPPC(base, block) != 0)
    {
        result |= 8;
    }
    return result;
}

ULONG PPCCallback(struct Base *base, void *args)
{
    return CallRun68K(base, args);
}

ULONG PPCReceive(struct Base *base, void *port)
{
    struct Msg *first = CallWaitPortPPC(base, port);
    struct Msg *msg = CallGetMsgPPC(base, port);
    ULONG type;

    if (!msg || (first != msg))
    {
        return 0;
    }
    type = msg->header[8];
    msg->body[1] = msg->body[0] + 1;
    CallReplyMsgPPC(base, msg);
    return type;
}

ULONG PPCTenArgs(ULONG a, ULONG b, ULONG c, ULONG d, ULONG e, ULONG f, ULONG g, ULONG h, ULONG i, ULONG j)
{
    return a + 2 * b + 3 * c + 4 * d + 5 * e + 6 * f + 7 * g + 8 * h + 9 * i + 10 * j;
}

ULONG PPCAsync(struct Base *base, volatile ULONG *shared)
{
    ULONG tries = 0;

    shared[0] = 1;
    while (!shared[1] && (tries < 250))
    {
        CallWaitTime(base, 0, 20000);
        tries++;
    }
    shared[2] = shared[1] + 1;
    return tries ? 4711 : 0;
}

ULONG PPCAsync68K(struct Base *base, ULONG *args)
{
    volatile ULONG *shared = (volatile ULONG *)args[13];
    ULONG result = 0, i;

    if (CallWaitFor68K(base, args) != 2)
    {
        result |= 1;
    }
    if (CallRun68K(base, args) != 0)
    {
        return result | 2;
    }
    for (i = 0; !shared[0] && (i < 100); i++)
    {
        CallWaitTime(base, 0, 20000);
    }
    if (!shared[0] || shared[2])
    {
        result |= 4;
    }
    if (CallRun68K(base, args) != 1)
    {
        result |= 8;
    }
    shared[1] = 41;
    if (CallWaitFor68K(base, args) != 0)
    {
        result |= 16;
    }
    if ((args[5] != 1234) || (shared[2] != 42))
    {
        result |= 32;
    }
    if (CallWaitFor68K(base, args) != 2)
    {
        result |= 64;
    }
    return result;
}
