#include "warpbase.h"

struct TagItem *WarpFindTagItem(struct WarpBase *base, Tag tag, const struct TagItem *list)
{
    return base->IUtility->FindTagItem(tag, list);
}

ULONG WarpGetTagData(struct WarpBase *base, Tag tag, ULONG value, const struct TagItem *list)
{
    return base->IUtility->GetTagData(tag, value, list);
}

struct TagItem *WarpNextTagItem(struct WarpBase *base, struct TagItem **list)
{
    return base->IUtility->NextTagItem(list);
}
