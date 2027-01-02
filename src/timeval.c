#include "warpbase.h"

void WarpAddTime(struct WarpBase *base, struct TimeVal *dest, const struct TimeVal *src)
{
    base->ITimer->AddTime(dest, src);
}

void WarpSubTime(struct WarpBase *base, struct TimeVal *dest, const struct TimeVal *src)
{
    base->ITimer->SubTime(dest, src);
}

LONG WarpCmpTime(struct WarpBase *base, struct TimeVal *dest, const struct TimeVal *src)
{
    return base->ITimer->CmpTime(dest, src);
}
