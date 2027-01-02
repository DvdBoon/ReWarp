#include <exec/interrupts.h>
#include <exec/memory.h>

#include "warpbase.h"

#define TRAP_UNHANDLED      0
#define TRAP_HANDLED        1

#define OP_X_FORM           31
#define OP_LFS              48
#define OP_STFDU            55

#define XO_LFSX             535
#define XO_STFIWX           983
#define XO_DCBZ             1014

#define FLAG_UPDATE         1
#define FLAG_DOUBLE         2
#define FLAG_STORE          4

#define XO_FORM_MASK        0x31f
#define XO_FORM_SHIFT       5

#define DCBZ_SIZE           32

#define SINGLE_SIGN         0x80000000
#define SINGLE_FRACTION     0x007fffff
#define SINGLE_HIDDEN       0x00800000
#define EXPONENT_OFFSET     896
#define SMALLEST_DENORMAL   874

static struct MMUIFace *IMMU;

void WarpTrapInit(struct WarpBase *base)
{
    IMMU = (struct MMUIFace *)base->IExec->GetInterface(base->SysLib, "MMU", 1, NULL);
}

BOOL WarpIsMapped(APTR address)
{
    return IMMU && !(IMMU->GetMemoryAttrs(address, 0) & MEMATTRF_NOT_MAPPED);
}

static ULONG Load(ULONG address)
{
    if (!(address & 3))
    {
        return *(volatile ULONG *)address;
    }

    volatile UBYTE *bytes = (volatile UBYTE *)address;
    ULONG value = 0;

    for (int i = 0; i < 4; i++)
    {
        value = (value << 8) | bytes[i];
    }
    return value;
}

static void Store(ULONG address, ULONG value)
{
    if (!(address & 3))
    {
        *(volatile ULONG *)address = value;
        return;
    }

    volatile UBYTE *bytes = (volatile UBYTE *)address;

    for (int i = 3; i >= 0; i--)
    {
        bytes[i] = value;
        value >>= 8;
    }
}

static uint64 SingleToDouble(ULONG single)
{
    uint64 sign = (uint64)(single & SINGLE_SIGN) << 32;
    ULONG exponent = (single >> 23) & 0xff;
    ULONG fraction = single & SINGLE_FRACTION;

    if (exponent == 0xff)
    {
        exponent = 0x7ff;
    }
    else if (exponent)
    {
        exponent += EXPONENT_OFFSET;
    }
    else if (fraction)
    {
        exponent = EXPONENT_OFFSET + 1;
        while (!(fraction & SINGLE_HIDDEN))
        {
            fraction <<= 1;
            exponent--;
        }
        fraction &= SINGLE_FRACTION;
    }

    return sign | ((uint64)exponent << 52) | ((uint64)fraction << 29);
}

static ULONG DoubleToSingle(uint64 value)
{
    ULONG high = value >> 32;
    ULONG sign = high & SINGLE_SIGN;
    ULONG exponent = (high >> 20) & 0x7ff;

    if (exponent > EXPONENT_OFFSET)
    {
        return (high & 0xc0000000) | ((ULONG)(value >> 29) & 0x3fffffff);
    }
    if (exponent < SMALLEST_DENORMAL)
    {
        return sign;
    }

    ULONG fraction = SINGLE_HIDDEN | ((ULONG)(value >> 29) & SINGLE_FRACTION);

    return sign | (fraction >> (EXPONENT_OFFSET + 1 - exponent));
}

static void Transfer(uint64 *fpr, ULONG address, ULONG form)
{
    if (form & FLAG_STORE)
    {
        if (form & FLAG_DOUBLE)
        {
            Store(address, *fpr >> 32);
            Store(address + 4, *fpr);
        }
        else
        {
            Store(address, DoubleToSingle(*fpr));
        }
    }
    else if (form & FLAG_DOUBLE)
    {
        uint64 high = Load(address);

        *fpr = (high << 32) | Load(address + 4);
    }
    else
    {
        *fpr = SingleToDouble(Load(address));
    }
}

static BOOL RunInstruction(struct ExceptionContext *context)
{
    ULONG code = *(ULONG *)context->ip;
    ULONG op = code >> 26;
    ULONG target = (code >> 21) & 31;
    ULONG ra = (code >> 16) & 31;
    ULONG address = ra ? context->gpr[ra] : 0;
    uint64 *fpr = (uint64 *)context->fpr + target;
    ULONG form;

    if ((op >= OP_LFS) && (op <= OP_STFDU))
    {
        address += (LONG)(WORD)code;
        form = op - OP_LFS;
    }
    else if (op == OP_X_FORM)
    {
        ULONG xo = (code >> 1) & 0x3ff;

        address += context->gpr[(code >> 11) & 31];
        if ((xo == XO_DCBZ) && !target)
        {
            address &= ~(DCBZ_SIZE - 1);
            for (ULONG i = 0; i < DCBZ_SIZE; i += 4)
            {
                Store(address + i, 0);
            }
            return TRUE;
        }
        if ((xo == XO_STFIWX) && (context->Flags & ECF_FPU))
        {
            Store(address, *fpr);
            return TRUE;
        }
        if ((xo & XO_FORM_MASK) != XO_LFSX)
        {
            return FALSE;
        }
        form = (xo - XO_LFSX) >> XO_FORM_SHIFT;
    }
    else
    {
        return FALSE;
    }

    if (!(context->Flags & ECF_FPU) || ((form & FLAG_UPDATE) && !ra))
    {
        return FALSE;
    }

    Transfer(fpr, address, form);
    if (form & FLAG_UPDATE)
    {
        context->gpr[ra] = address;
    }
    return TRUE;
}

ULONG WarpAlignmentTrap(struct ExceptionContext *context, struct WarpBase *base)
{
    if (!(context->Flags & ECF_FULL_GPRS) || !RunInstruction(context))
    {
        return TRAP_UNHANDLED;
    }

    context->ip += 4;
    if (!++base->AlignmentExcLow)
    {
        base->AlignmentExcHigh++;
    }
    return TRAP_HANDLED;
}
