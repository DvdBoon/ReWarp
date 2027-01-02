#include <exec/execbase.h>

#include "warpbase.h"

#define CACHE_DCACHEFLUSH   5
#define CACHE_ICACHEINV     10
#define CACHE_DCACHEINV     11

#define WHOLE_CACHE         0xffffffff

void WarpSetCache(struct WarpBase *base, ULONG function, APTR start, ULONG length)
{
    ULONG caches;

    switch (function)
    {
        case CACHE_DCACHEFLUSH:
        case CACHE_DCACHEINV:
            caches = CACRF_ClearD;
            break;

        case CACHE_ICACHEINV:
            caches = CACRF_ClearD | CACRF_ClearI;
            break;

        default:
            return;
    }

    if (!start || !length)
    {
        start = NULL;
        length = WHOLE_CACHE;
    }

    base->IExec->CacheClearE(start, length, caches);
}

void WarpSetCache68K(const struct Regs68K *regs)
{
    WarpSetCache(regs->A6, regs->D0, (APTR)regs->A0, regs->D1);
}
