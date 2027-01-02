#include "warpbase.h"

#define SSPPC_SUCCESS       -1
#define UNISEM_SUCCESS      -1
#define UNISEM_NOTUNIQUE    0
#define ATTEMPT_SUCCESS     -1
#define ATTEMPT_FAILURE     0

#define TRY_INTERVAL        5000

LONG WarpInitSemaphore(struct WarpBase *base, struct SignalSemaphore *sem)
{
    base->IExec->InitSemaphore(sem);
    return SSPPC_SUCCESS;
}

LONG WarpAddSemaphore(struct WarpBase *base, struct SignalSemaphore *sem)
{
    base->IExec->AddSemaphore(sem);
    return SSPPC_SUCCESS;
}

void WarpRemSemaphore(struct WarpBase *base, struct SignalSemaphore *sem)
{
    base->IExec->RemSemaphore(sem);
}

void WarpObtainSemaphore(struct WarpBase *base, struct SignalSemaphore *sem)
{
    base->IExec->ObtainSemaphore(sem);
}

void WarpObtainSemaphoreShared(struct WarpBase *base, struct SignalSemaphore *sem)
{
    base->IExec->ObtainSemaphoreShared(sem);
}

void WarpReleaseSemaphore(struct WarpBase *base, struct SignalSemaphore *sem)
{
    base->IExec->ReleaseSemaphore(sem);
}

LONG WarpAttemptSemaphore(struct WarpBase *base, struct SignalSemaphore *sem)
{
    return base->IExec->AttemptSemaphore(sem) ? ATTEMPT_SUCCESS : ATTEMPT_FAILURE;
}

LONG WarpAttemptSemaphoreShared(struct WarpBase *base, struct SignalSemaphore *sem)
{
    return base->IExec->AttemptSemaphoreShared(sem) ? ATTEMPT_SUCCESS : ATTEMPT_FAILURE;
}

LONG WarpTrySemaphore(struct WarpBase *base, struct SignalSemaphore *sem, ULONG timeout)
{
    while (!base->IExec->AttemptSemaphore(sem))
    {
        if (!timeout)
        {
            return ATTEMPT_FAILURE;
        }

        ULONG interval = (timeout < TRY_INTERVAL) ? timeout : TRY_INTERVAL;
        WarpWaitTime(base, 0, interval);
        timeout -= interval;
    }
    return ATTEMPT_SUCCESS;
}

struct SignalSemaphore *WarpFindSemaphore(struct WarpBase *base, CONST_STRPTR name)
{
    struct ExecIFace *IExec = base->IExec;

    IExec->Forbid();
    struct SignalSemaphore *sem = IExec->FindSemaphore(name);
    IExec->Permit();

    return sem;
}

LONG WarpAddUniqueSemaphore(struct WarpBase *base, struct SignalSemaphore *sem)
{
    struct ExecIFace *IExec = base->IExec;
    LONG result = UNISEM_NOTUNIQUE;

    IExec->Forbid();
    if (!IExec->FindSemaphore(sem->ss_Link.ln_Name))
    {
        IExec->AddSemaphore(sem);
        result = UNISEM_SUCCESS;
    }
    IExec->Permit();

    return result;
}

void WarpProcure(struct WarpBase *base, struct SignalSemaphore *sem, struct SemaphoreMessage *bid)
{
    base->IExec->Procure(sem, bid);
}

void WarpVacate(struct WarpBase *base, struct SignalSemaphore *sem, struct SemaphoreMessage *bid)
{
    base->IExec->Vacate(sem, bid);
}
