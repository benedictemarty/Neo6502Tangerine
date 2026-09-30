/* SPDX-License-Identifier: EUPL-1.2 */
/* Tests de la VIA 6522 (src/via6522.c) : registres, timers (synchronisation MAME), ports, lignes. */
#include "../src/via6522.h"

#include <stdio.h>
#include <stdlib.h>

static int failures, passes;
#define CHECK(cond) do { if (cond) passes++; else { failures++; printf("FAIL  %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

static via6522 v;
static void ticks(int n) { while (n--) via_tick(&v); }

static void test_power_on(void)
{
    via_init(&v);
    CHECK(via_peek(&v, VIA_T1LL) == 0xF3 && via_peek(&v, VIA_T1LH) == 0xB5);
    CHECK(via_peek(&v, VIA_IER) == 0x80);
    CHECK(via_peek(&v, VIA_IFR) == 0x00);
    CHECK(!via_irq(&v));
    CHECK(via_peek(&v, VIA_ORB) == 0xFF);            /* entrées à 1 par défaut */
    CHECK(via_port_b(&v) == 0xFF);
}

static void test_t1_one_shot(void)
{
    via_init(&v);
    via_write(&v, VIA_IER, 0xC0);                    /* T1 autorisé */
    via_write(&v, VIA_ACR, 0x80);                    /* PB7 piloté par T1 */
    via_write(&v, VIA_T1CL, 10);
    via_write(&v, VIA_T1CH, 0);
    CHECK(via_peek(&v, VIA_T1CL) == 10);             /* restant - 3 */
    CHECK(!(via_port_b(&v) & 0x80));                 /* PB7 bas pendant le comptage */
    ticks(12);
    CHECK(!(v.ifr & VIA_INT_T1));
    ticks(1);                                        /* N + 3 = 13 cycles */
    CHECK(v.ifr & VIA_INT_T1);
    CHECK(via_irq(&v));
    CHECK(via_peek(&v, VIA_IFR) == 0xC0);
    CHECK(via_port_b(&v) & 0x80);                    /* PB7 remonte */
    CHECK(via_peek(&v, VIA_T1CL) == 0xFD && via_peek(&v, VIA_T1CH) == 0xFF);
    ticks(1);
    CHECK(via_peek(&v, VIA_T1CL) == 0xFC);           /* continue de décompter */
    ticks(100);
    CHECK(v.ifr & VIA_INT_T1);                       /* un seul déclenchement, non effacé */
    (void)via_read(&v, VIA_T1CL);
    CHECK(!(v.ifr & VIA_INT_T1));                    /* lecture de T1C-L : acquittement */
    ticks(70000);
    CHECK(!(v.ifr & VIA_INT_T1));                    /* pas de nouvel IRQ en mode monocoup */
}

static void test_t1_free_run(void)
{
    via_init(&v);
    via_write(&v, VIA_ACR, 0xC0);                    /* roue libre, sortie PB7 */
    via_write(&v, VIA_T1CL, 5);
    via_write(&v, VIA_T1CH, 0);
    int toggles = 0, irqs = 0;
    bool pb7 = via_port_b(&v) & 0x80;
    for (int i = 0; i < 80; i++) {
        via_tick(&v);
        bool now = via_port_b(&v) & 0x80;
        if (now != pb7) toggles++;
        pb7 = now;
        if (v.ifr & VIA_INT_T1) { irqs++; via_write(&v, VIA_IFR, VIA_INT_T1); }
    }
    CHECK(irqs == 10);                               /* 80 / (5 + 3) */
    CHECK(toggles == 10);
    via_write(&v, VIA_T1LL, 1);                      /* nouveau latch pris au rechargement suivant */
    CHECK(via_peek(&v, VIA_T1LL) == 1);
}

/* Écrire l'ACR en roue libre relance T1 depuis la valeur courante du compteur (MAME). */
static void test_acr_restarts_t1(void)
{
    via_init(&v);
    ticks(10);                                       /* T1 inactif : $FFFF - 10 */
    CHECK(via_peek(&v, VIA_T1CL) == 0xF5 && via_peek(&v, VIA_T1CH) == 0xFF);
    via_write(&v, VIA_ACR, 0x40);
    CHECK(v.t1_active);
    CHECK(via_peek(&v, VIA_T1CL) == 0xF5);           /* même valeur, désormais active */
    ticks(0xFFF5 + 2);
    CHECK(!(v.ifr & VIA_INT_T1));
    ticks(1);
    CHECK(v.ifr & VIA_INT_T1);                        /* expire après compteur + 3 cycles */
    via_init(&v);
    via_write(&v, VIA_ACR, 0x00);                    /* monocoup : pas de relance */
    CHECK(!v.t1_active);
}

static void test_t2(void)
{
    via_init(&v);
    via_write(&v, VIA_T2CL, 4);
    via_write(&v, VIA_T2CH, 0);
    CHECK(via_peek(&v, VIA_T2CL) == 4);
    ticks(6);
    CHECK(!(v.ifr & VIA_INT_T2));
    ticks(1);
    CHECK(v.ifr & VIA_INT_T2);
    CHECK(via_peek(&v, VIA_T2CH) == 0xFF && via_peek(&v, VIA_T2CL) == 0xFD);
    (void)via_read(&v, VIA_T2CH);
    CHECK(v.ifr & VIA_INT_T2);                       /* T2C-H n'acquitte pas */
    (void)via_read(&v, VIA_T2CL);
    CHECK(!(v.ifr & VIA_INT_T2));
    /* Mesure façon XBUG : relance à $FF0C, lecture de l'octet fort après 700 cycles. */
    via_write(&v, VIA_T2CL, 0x0C);
    via_write(&v, VIA_T2CH, 0xFF);
    ticks(700);
    CHECK(via_peek(&v, VIA_T2CH) == (uint8_t)((0xFF0C + 3 - 700 - 3) >> 8));
    /* Comptage d'impulsions (ACR bit 5) : pas de décompte sur l'horloge. */
    via_write(&v, VIA_ACR, 0x20);
    uint16_t before = via_peek(&v, VIA_T2CL) | (via_peek(&v, VIA_T2CH) << 8);
    via_write(&v, VIA_T2CH, 0x10);                   /* pas de relance en comptage d'impulsions */
    CHECK((via_peek(&v, VIA_T2CL) | (via_peek(&v, VIA_T2CH) << 8)) == before);
}

static void test_interrupt_registers(void)
{
    via_init(&v);
    via_write(&v, VIA_IER, 0x82);                    /* CA1 */
    CHECK(via_peek(&v, VIA_IER) == 0x82);
    via_write(&v, VIA_IER, 0x02);                    /* effacement */
    CHECK(via_peek(&v, VIA_IER) == 0x80);
    v.ifr = VIA_INT_CB1 | VIA_INT_T2;
    CHECK(!via_irq(&v) && via_peek(&v, VIA_IFR) == 0x30);
    via_write(&v, VIA_IER, 0xA0);
    CHECK(via_irq(&v) && via_peek(&v, VIA_IFR) == 0xB0);
    via_write(&v, VIA_IFR, 0x20);
    CHECK(!via_irq(&v) && via_peek(&v, VIA_IFR) == 0x10);
}

static void test_ports(void)
{
    via_init(&v);
    v.in_b = 0x0F;
    via_write(&v, VIA_DDRB, 0xF0);
    via_write(&v, VIA_ORB, 0xA5);
    CHECK(via_peek(&v, VIA_ORB) == 0xAF);            /* sorties 0xA0 + entrées 0x0F */
    CHECK(via_port_b(&v) == 0xAF);                   /* sorties + tirage à 1 */
    v.in_a = 0x3C;
    via_write(&v, VIA_DDRA, 0x00);
    CHECK(via_peek(&v, VIA_ORA) == 0x3C && via_peek(&v, VIA_ORA_NH) == 0x3C);
    via_write(&v, VIA_ACR, 0x80);
    CHECK(via_peek(&v, VIA_ORB) & 0x80);             /* PB7 = état du timer (haut au reset) */
}

static void test_control_lines(void)
{
    via_init(&v);
    via_write(&v, VIA_PCR, 0x40);                    /* CB2 : entrée, front montant */
    via_set_cb2(&v, false);
    CHECK(!(v.ifr & VIA_INT_CB2));
    via_set_cb2(&v, true);
    CHECK(v.ifr & VIA_INT_CB2);
    (void)via_read(&v, VIA_ORB);
    CHECK(!(v.ifr & VIA_INT_CB2));                   /* effacé par l'accès au port B */
    via_write(&v, VIA_PCR, 0x60);                    /* CB2 indépendant, front montant */
    via_set_cb2(&v, false);
    via_set_cb2(&v, true);
    (void)via_read(&v, VIA_ORB);
    CHECK(v.ifr & VIA_INT_CB2);                      /* non effacé en mode indépendant */
    via_write(&v, VIA_PCR, 0x00);                    /* CB2 front descendant */
    via_write(&v, VIA_IFR, 0x7F);
    via_set_cb2(&v, false);
    CHECK(v.ifr & VIA_INT_CB2);
    via_write(&v, VIA_PCR, 0x01);                    /* CA1 front montant */
    via_set_ca1(&v, false);
    via_set_ca1(&v, true);
    CHECK(v.ifr & VIA_INT_CA1);
    (void)via_read(&v, VIA_ORA_NH);
    CHECK(v.ifr & VIA_INT_CA1);                      /* ORA sans poignée de main : pas d'effacement */
    (void)via_read(&v, VIA_ORA);
    CHECK(!(v.ifr & VIA_INT_CA1));
    via_set_cb1(&v, true);
    via_set_cb1(&v, false);
    CHECK(v.ifr & VIA_INT_CB1);                      /* CB1 front descendant (PCR bit 4 = 0) */
}

int main(void)
{
    test_power_on();
    test_t1_one_shot();
    test_t1_free_run();
    test_acr_restarts_t1();
    test_t2();
    test_interrupt_registers();
    test_ports();
    test_control_lines();
    printf("---- via6522 : %d vérification(s) réussie(s), %d échec(s)\n", passes, failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
