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
void *CallAllocVecPPC(struct Base *, ULONG, ULONG, ULONG) = "\tlwz\t0,-322(3)\n\tmtlr\t0\n\tblrl";
long CallFreeVecPPC(struct Base *, void *) = "\tlwz\t0,-328(3)\n\tmtlr\t0\n\tblrl";
struct Msg *CallWaitPortPPC(struct Base *, void *) = "\tlwz\t0,-628(3)\n\tmtlr\t0\n\tblrl";
struct Msg *CallGetMsgPPC(struct Base *, void *) = "\tlwz\t0,-640(3)\n\tmtlr\t0\n\tblrl";
void CallReplyMsgPPC(struct Base *, struct Msg *) = "\tlwz\t0,-646(3)\n\tmtlr\t0\n\tblrl";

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
