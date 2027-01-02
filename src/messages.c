#include <exec/memory.h>
#include <exec/exectags.h>
#include <exec/ports.h>

#include "warpbase.h"

#define NT_XMSG68K          102
#define NT_XMSGPPC          103

#define UNIPORT_SUCCESS     -1
#define UNIPORT_NOTUNIQUE   0
#define PUBMSG_SUCCESS      -1
#define PUBMSG_NOPORT       0

#define PORTPPC_SIZE        100
#define XMSG_ALIGNMENT      32

struct MsgPort *WarpCreateMsgPort(struct WarpBase *base)
{
    const struct TagItem tags[] =
    {
        { ASOPORT_Size, PORTPPC_SIZE },
        { TAG_DONE,     0 }
    };

    return base->IExec->AllocSysObject(ASOT_PORT, tags);
}

void WarpDeleteMsgPort(struct WarpBase *base, struct MsgPort *port)
{
    base->IExec->FreeSysObject(ASOT_PORT, port);
}

void WarpAddPort(struct WarpBase *base, struct MsgPort *port)
{
    base->IExec->AddPort(port);
}

void WarpRemPort(struct WarpBase *base, struct MsgPort *port)
{
    base->IExec->RemPort(port);
}

struct MsgPort *WarpFindPort(struct WarpBase *base, CONST_STRPTR name)
{
    struct ExecIFace *IExec = base->IExec;

    IExec->Forbid();
    struct MsgPort *port = IExec->FindPort(name);
    IExec->Permit();

    return port;
}

LONG WarpAddUniquePort(struct WarpBase *base, struct MsgPort *port)
{
    struct ExecIFace *IExec = base->IExec;
    LONG result = UNIPORT_NOTUNIQUE;

    IExec->Forbid();
    if (!IExec->FindPort(port->mp_Node.ln_Name))
    {
        IExec->AddPort(port);
        result = UNIPORT_SUCCESS;
    }
    IExec->Permit();

    return result;
}

struct Message *WarpWaitPort(struct WarpBase *base, struct MsgPort *port)
{
    return base->IExec->WaitPort(port);
}

void WarpPutMsg(struct WarpBase *base, struct MsgPort *port, struct Message *message)
{
    base->IExec->PutMsg(port, message);
}

struct Message *WarpGetMsg(struct WarpBase *base, struct MsgPort *port)
{
    return base->IExec->GetMsg(port);
}

void WarpReplyMsg(struct WarpBase *base, struct Message *message)
{
    base->IExec->ReplyMsg(message);
}

LONG WarpPutPublicMsg(struct WarpBase *base, CONST_STRPTR name, struct Message *message)
{
    struct ExecIFace *IExec = base->IExec;
    LONG result = PUBMSG_NOPORT;

    IExec->Forbid();
    struct MsgPort *port = IExec->FindPort(name);
    if (port)
    {
        IExec->PutMsg(port, message);
        result = PUBMSG_SUCCESS;
    }
    IExec->Permit();

    return result;
}

struct MsgPort *WarpSetReplyPort(struct WarpBase *base __attribute__((unused)), struct Message *message, struct MsgPort *port)
{
    struct MsgPort *old = message->mn_ReplyPort;

    message->mn_ReplyPort = port;
    return old;
}

static struct Message *AllocXMsg(struct WarpBase *base, ULONG bodySize, struct MsgPort *replyPort)
{
    ULONG size = (bodySize + sizeof(struct Message) + XMSG_ALIGNMENT - 1) & -XMSG_ALIGNMENT;
    struct Message *message = WarpAllocAligned(base, size, MEMF_CLEAR, XMSG_ALIGNMENT);

    if (message)
    {
        message->mn_ReplyPort = replyPort;
        message->mn_Length = size;
    }
    return message;
}

static void PutXMsg(struct WarpBase *base, struct MsgPort *port, struct Message *message, UBYTE type)
{
    struct ExecIFace *IExec = base->IExec;

    IExec->Disable();
    IExec->PutMsg(port, message);
    message->mn_Node.ln_Type = type;
    IExec->Enable();
}

struct Message *WarpAllocXMsgPPC(struct WarpBase *base, ULONG bodySize, struct MsgPort *replyPort)
{
    return AllocXMsg(base, bodySize, replyPort);
}

void WarpFreeXMsgPPC(struct WarpBase *base, struct Message *message)
{
    base->IExec->FreeVec(message);
}

void WarpPutXMsgPPC(struct WarpBase *base, struct MsgPort *port, struct Message *message)
{
    PutXMsg(base, port, message, NT_XMSGPPC);
}

struct Message *WarpAllocXMsg68K(const struct Regs68K *regs)
{
    return AllocXMsg(regs->A6, regs->D0, (struct MsgPort *)regs->A0);
}

void WarpFreeXMsg68K(const struct Regs68K *regs)
{
    regs->A6->IExec->FreeVec((APTR)regs->A0);
}

void WarpPutXMsg68K(const struct Regs68K *regs)
{
    PutXMsg(regs->A6, (struct MsgPort *)regs->A0, (struct Message *)regs->A1, NT_XMSG68K);
}
