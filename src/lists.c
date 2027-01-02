#include "warpbase.h"

void WarpInsert(struct WarpBase *base, struct List *list, struct Node *node, struct Node *pred)
{
    base->IExec->Insert(list, node, pred);
}

void WarpAddHead(struct WarpBase *base, struct List *list, struct Node *node)
{
    base->IExec->AddHead(list, node);
}

void WarpAddTail(struct WarpBase *base, struct List *list, struct Node *node)
{
    base->IExec->AddTail(list, node);
}

void WarpRemove(struct WarpBase *base, struct Node *node)
{
    base->IExec->Remove(node);
}

struct Node *WarpRemHead(struct WarpBase *base, struct List *list)
{
    return base->IExec->RemHead(list);
}

struct Node *WarpRemTail(struct WarpBase *base, struct List *list)
{
    return base->IExec->RemTail(list);
}

void WarpEnqueue(struct WarpBase *base, struct List *list, struct Node *node)
{
    base->IExec->Enqueue(list, node);
}

struct Node *WarpFindName(struct WarpBase *base, struct List *list, CONST_STRPTR name)
{
    return base->IExec->FindName(list, name);
}

void WarpNewList(struct WarpBase *base, struct List *list)
{
    base->IExec->NewList(list);
}
