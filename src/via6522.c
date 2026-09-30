/* SPDX-License-Identifier: EUPL-1.2 */
#include "via6522.h"

#include <string.h>

#ifdef MT_PICO
#define VIA_HOT __attribute__((section(".time_critical.via")))
#else
#define VIA_HOT
#endif

#define IFR_DELAY 3

static uint16_t t1_value(const via6522 *v) { return (uint16_t)(v->t1ll | (v->t1lh << 8)); }
static uint16_t t2_value(const via6522 *v) { return (uint16_t)(v->t2ll | (v->t2lh << 8)); }

/* PCR : CA2/CB2 en entrée « indépendante » = le drapeau n'est pas effacé par l'accès au port. */
static bool ca2_independent(const via6522 *v) { return (v->pcr & 0x0A) == 0x02; }
static bool cb2_independent(const via6522 *v) { return (v->pcr & 0xA0) == 0x20; }

void via_init(via6522 *v)
{
    memset(v, 0, sizeof *v);
    v->t1ll = 0xF3; v->t1lh = 0xB5;          /* valeurs de MAME (device_start) */
    v->t2ll = 0xFF; v->t2lh = 0xFF;
    v->t1_free = 0xFFFF; v->t2_free = 0xFFFF;
    v->in_a = v->in_b = 0xFF;
    v->ca1 = v->ca2 = v->cb1 = v->cb2 = true;
    via_reset(v);
}

void via_reset(via6522 *v)
{
    v->ora = v->orb = v->ddra = v->ddrb = 0;
    v->pcr = v->acr = v->ier = v->ifr = 0;
    v->t1_active = v->t2_active = false;
    v->pb7 = true;
}

VIA_HOT static uint16_t t1_counter(const via6522 *v)
{
    return v->t1_active ? (uint16_t)(v->t1_left - IFR_DELAY) : v->t1_free;
}

VIA_HOT static uint16_t t2_counter(const via6522 *v)
{
    if (!v->t2_active) return v->t2_free;
    return v->t2_left > IFR_DELAY ? (uint16_t)(v->t2_left - IFR_DELAY) : 0;
}

VIA_HOT static uint8_t port_b_in(const via6522 *v)
{
    uint8_t b = (uint8_t)((v->orb & v->ddrb) | (v->in_b & ~v->ddrb));
    if (v->acr & 0x80) b = (uint8_t)((b & 0x7F) | (v->pb7 ? 0x80 : 0));
    return b;
}

VIA_HOT uint8_t via_peek(const via6522 *v, uint8_t reg)
{
    switch (reg & 0x0F) {
    case VIA_ORB:    return port_b_in(v);
    case VIA_ORA:
    case VIA_ORA_NH: return (uint8_t)((v->ora & v->ddra) | (v->in_a & ~v->ddra));
    case VIA_DDRB:   return v->ddrb;
    case VIA_DDRA:   return v->ddra;
    case VIA_T1CL:   return (uint8_t)t1_counter(v);
    case VIA_T1CH:   return (uint8_t)(t1_counter(v) >> 8);
    case VIA_T1LL:   return v->t1ll;
    case VIA_T1LH:   return v->t1lh;
    case VIA_T2CL:   return (uint8_t)t2_counter(v);
    case VIA_T2CH:   return (uint8_t)(t2_counter(v) >> 8);
    case VIA_SR:     return v->sr;
    case VIA_ACR:    return v->acr;
    case VIA_PCR:    return v->pcr;
    case VIA_IFR:    return (uint8_t)(v->ifr | (via_irq(v) ? 0x80 : 0));
    default:         return (uint8_t)(v->ier | 0x80);   /* VIA_IER */
    }
}

VIA_HOT uint8_t via_read(via6522 *v, uint8_t reg)
{
    uint8_t value = via_peek(v, reg);
    switch (reg & 0x0F) {
    case VIA_ORB:  v->ifr &= (uint8_t)~(VIA_INT_CB1 | (cb2_independent(v) ? 0 : VIA_INT_CB2)); break;
    case VIA_ORA:  v->ifr &= (uint8_t)~(VIA_INT_CA1 | (ca2_independent(v) ? 0 : VIA_INT_CA2)); break;
    case VIA_T1CL: v->ifr &= (uint8_t)~VIA_INT_T1; break;
    case VIA_T2CL: v->ifr &= (uint8_t)~VIA_INT_T2; break;
    case VIA_SR:   v->ifr &= (uint8_t)~VIA_INT_SR; break;
    default: break;
    }
    return value;
}

VIA_HOT void via_write(via6522 *v, uint8_t reg, uint8_t value)
{
    switch (reg & 0x0F) {
    case VIA_ORB:
        v->orb = value;
        v->ifr &= (uint8_t)~(VIA_INT_CB1 | (cb2_independent(v) ? 0 : VIA_INT_CB2));
        break;
    case VIA_ORA:
        v->ora = value;
        v->ifr &= (uint8_t)~(VIA_INT_CA1 | (ca2_independent(v) ? 0 : VIA_INT_CA2));
        break;
    case VIA_ORA_NH: v->ora = value; break;
    case VIA_DDRB:   v->ddrb = value; break;
    case VIA_DDRA:   v->ddra = value; break;
    case VIA_T1CL:
    case VIA_T1LL:   v->t1ll = value; break;
    case VIA_T1CH:
        v->t1lh = value;
        v->ifr &= (uint8_t)~VIA_INT_T1;
        v->pb7 = false;
        v->t1_left = (uint32_t)t1_value(v) + IFR_DELAY;
        v->t1_active = true;
        break;
    case VIA_T1LH:
        v->t1lh = value;
        v->ifr &= (uint8_t)~VIA_INT_T1;
        break;
    case VIA_T2CL:   v->t2ll = value; break;
    case VIA_T2CH:
        v->t2lh = value;
        v->ifr &= (uint8_t)~VIA_INT_T2;
        if (!(v->acr & 0x20)) {
            v->t2_left = (uint32_t)t2_value(v) + IFR_DELAY;
            v->t2_active = true;
        }
        break;
    case VIA_SR:  v->sr = value; v->ifr &= (uint8_t)~VIA_INT_SR; break;
    case VIA_ACR: {
        uint16_t counter1 = t1_counter(v);
        v->acr = value;
        if (v->acr & 0x40) {                            /* roue libre : T1 relancé depuis son compteur (MAME) */
            v->t1_left = (uint32_t)counter1 + IFR_DELAY;
            v->t1_active = true;
        }
        break;
    }
    case VIA_PCR: v->pcr = value; break;
    case VIA_IFR: v->ifr &= (uint8_t)~(value & 0x7F); break;
    default:                                            /* VIA_IER */
        if (value & 0x80) v->ier |= value & 0x7F;
        else v->ier &= (uint8_t)~(value & 0x7F);
        break;
    }
}

VIA_HOT void via_tick(via6522 *v)
{
    if (v->t1_active) {
        if (--v->t1_left == 0) {
            if (v->acr & 0x40) {                            /* roue libre */
                if (t1_value(v) > 0) v->pb7 = !v->pb7;
                v->t1_left = (uint32_t)t1_value(v) + IFR_DELAY;
            } else {
                v->pb7 = true;
                v->t1_active = false;
                v->t1_free = (uint16_t)(0xFFFF - (IFR_DELAY - 1));
            }
            v->ifr |= VIA_INT_T1;
        }
    } else {
        v->t1_free--;
    }
    if (v->t2_active) {
        if (--v->t2_left == 0) {
            v->t2_active = false;
            v->t2_free = (uint16_t)(0xFFFF - (IFR_DELAY - 1));
            v->ifr |= VIA_INT_T2;
        }
    } else if (!(v->acr & 0x20)) {
        v->t2_free--;
    }
}

VIA_HOT bool via_irq(const via6522 *v) { return (v->ifr & v->ier & 0x7F) != 0; }

uint8_t via_port_b(const via6522 *v)
{
    uint8_t b = (uint8_t)((v->orb & v->ddrb) | (0xFF & ~v->ddrb));
    if (v->acr & 0x80) b = (uint8_t)((b & 0x7F) | (v->pb7 ? 0x80 : 0));
    return b;
}

uint8_t via_port_a(const via6522 *v) { return (uint8_t)((v->ora & v->ddra) | (0xFF & ~v->ddra)); }

/* Front actif selon le PCR (bit à 1 = front montant). */
static bool edge(bool old, bool now, bool rising) { return rising ? (!old && now) : (old && !now); }

void via_set_ca1(via6522 *v, bool level)
{
    if (edge(v->ca1, level, v->pcr & 0x01)) v->ifr |= VIA_INT_CA1;
    v->ca1 = level;
}

void via_set_cb1(via6522 *v, bool level)
{
    if (edge(v->cb1, level, v->pcr & 0x10)) v->ifr |= VIA_INT_CB1;
    v->cb1 = level;
}

void via_set_cb2(via6522 *v, bool level)
{
    if (!(v->pcr & 0x80) && edge(v->cb2, level, v->pcr & 0x40)) v->ifr |= VIA_INT_CB2;
    v->cb2 = level;
}
