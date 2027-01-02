#include <exec/exectags.h>
#include <exec/ports.h>
#include <devices/timer.h>

#include "warpbase.h"

#define MICROS_PER_SECOND   1000000

LONG WarpAllocSignal(struct WarpBase *base, LONG signal)
{
    return base->IExec->AllocSignal((BYTE)signal);
}

void WarpFreeSignal(struct WarpBase *base, LONG signal)
{
    base->IExec->FreeSignal((BYTE)signal);
}

ULONG WarpSetSignal(struct WarpBase *base, ULONG signals, ULONG mask)
{
    return base->IExec->SetSignal(signals, mask);
}

void WarpSignal(struct WarpBase *base, struct Task *task, ULONG signals)
{
    struct Task *target = WarpRealTask(task);

    if (target)
    {
        base->IExec->Signal(target, signals);
    }
}

ULONG WarpWait(struct WarpBase *base, ULONG signals)
{
    return base->IExec->Wait(signals);
}

static ULONG WaitForTimer(struct ExecIFace *IExec, struct MsgPort *port, struct TimeRequest *request,
                          ULONG signals, ULONG microseconds)
{
    request->Request.io_Command = TR_ADDREQUEST;
    request->Time.Seconds = microseconds / MICROS_PER_SECOND;
    request->Time.Microseconds = microseconds % MICROS_PER_SECOND;
    IExec->SendIO((struct IORequest *)request);

    ULONG timer = 1UL << port->mp_SigBit;
    ULONG received = IExec->Wait(signals | timer);

    if (!IExec->CheckIO((struct IORequest *)request))
    {
        IExec->AbortIO((struct IORequest *)request);
    }
    IExec->WaitIO((struct IORequest *)request);

    return received & ~timer;
}

ULONG WarpWaitTime(struct WarpBase *base, ULONG signals, ULONG microseconds)
{
    struct ExecIFace *IExec = base->IExec;
    ULONG received = 0;
    BOOL waited = FALSE;

    if (microseconds)
    {
        static const struct TagItem portTags[] = { { TAG_DONE, 0 } };
        struct MsgPort *port = IExec->AllocSysObject(ASOT_PORT, portTags);

        if (port)
        {
            const struct TagItem requestTags[] =
            {
                { ASOIOR_ReplyPort, (ULONG)port },
                { ASOIOR_Size,      sizeof(struct TimeRequest) },
                { TAG_DONE,         0 }
            };
            struct TimeRequest *request = IExec->AllocSysObject(ASOT_IOREQUEST, requestTags);

            if (request)
            {
                if (!IExec->OpenDevice("timer.device", UNIT_MICROHZ, (struct IORequest *)request, 0))
                {
                    received = WaitForTimer(IExec, port, request, signals, microseconds);
                    waited = TRUE;
                    IExec->CloseDevice((struct IORequest *)request);
                }
                IExec->FreeSysObject(ASOT_IOREQUEST, request);
            }
            IExec->FreeSysObject(ASOT_PORT, port);
        }
    }

    return waited ? received : (IExec->SetSignal(0, signals) & signals);
}
