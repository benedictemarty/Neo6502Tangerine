/* SPDX-License-Identifier: EUPL-1.2 */
/* Tests de la conversion clavier USB HID -> ASCII (src/hid_keys.c). */
#include "../src/hid_keys.h"

#include <stdio.h>
#include <stdlib.h>

static int failures, passes;
#define CHECK(cond) do { if (cond) passes++; else { failures++; printf("FAIL  %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

int main(void)
{
    CHECK(hk_to_ascii(0x04, 0) == 'A');                     /* majuscule par défaut */
    CHECK(hk_to_ascii(0x1D, 0) == 'Z');
    CHECK(hk_to_ascii(0x04, HK_MOD_LSHIFT) == 'a');         /* Maj : minuscule */
    CHECK(hk_to_ascii(0x04, HK_MOD_RSHIFT) == 'a');
    CHECK(hk_to_ascii(0x06, HK_MOD_LCTRL) == 0x03);         /* Ctrl+C */
    CHECK(hk_to_ascii(0x1E, 0) == '1');
    CHECK(hk_to_ascii(0x1E, HK_MOD_LSHIFT) == '!');
    CHECK(hk_to_ascii(0x27, 0) == '0');
    CHECK(hk_to_ascii(0x28, 0) == 0x0D);                    /* Entrée */
    CHECK(hk_to_ascii(0x58, 0) == 0x0D);                    /* Entrée du pavé */
    CHECK(hk_to_ascii(0x29, 0) == 0x1B);                    /* Échap */
    CHECK(hk_to_ascii(0x2A, 0) == 0x7F);                    /* Retour arrière -> DEL */
    CHECK(hk_to_ascii(0x2C, 0) == ' ');
    CHECK(hk_to_ascii(0x33, HK_MOD_LSHIFT) == ':');
    CHECK(hk_to_ascii(0x38, 0) == '/');
    CHECK(hk_to_ascii(0x32, 0) == -1);                      /* touche non-US */
    CHECK(hk_to_ascii(0x3A, 0) == -1);                      /* F1 */
    CHECK(hk_to_ascii(0x00, 0) == -1);

    uint8_t none[6] = {0}, out[6];
    uint8_t a[6] = {0x04, 0, 0, 0, 0, 0};
    uint8_t ab[6] = {0x04, 0x05, 0, 0, 0, 0};
    uint8_t rollover[6] = {1, 1, 1, 1, 1, 1};
    CHECK(hk_new_keys(none, a, 0, out) == 1 && out[0] == 'A');
    CHECK(hk_new_keys(a, a, 0, out) == 0);                  /* touche maintenue : pas de répétition */
    CHECK(hk_new_keys(a, ab, 0, out) == 1 && out[0] == 'B');
    CHECK(hk_new_keys(ab, none, 0, out) == 0);              /* relâchement */
    CHECK(hk_new_keys(none, rollover, 0, out) == 0);        /* erreur de roll-over ignorée */

    uint8_t f1[6] = {HK_F1, 0x04, 0, 0, 0, 0};
    CHECK(hk_new_raw(none, f1, out) == 2 && out[0] == HK_F1 && out[1] == 0x04);
    CHECK(hk_new_raw(f1, f1, out) == 0);
    CHECK(hk_new_raw(none, rollover, out) == 0);
    CHECK(hk_to_ascii(HK_F12, 0) == -1 && hk_to_ascii(HK_ESC, 0) == 0x1B);

    /* AZERTY français */
    CHECK(hk_layout() == HK_QWERTY);
    hk_set_layout(HK_AZERTY);
    CHECK(hk_layout() == HK_AZERTY);
    CHECK(hk_to_ascii(0x14, 0) == 'A' && hk_to_ascii(0x1A, 0) == 'Z');     /* positions Q et W */
    CHECK(hk_to_ascii(0x04, 0) == 'Q' && hk_to_ascii(0x1D, 0) == 'W');
    CHECK(hk_to_ascii(0x33, 0) == 'M' && hk_to_ascii(0x33, HK_MOD_LSHIFT) == 'm');
    CHECK(hk_to_ascii(0x14, HK_MOD_LSHIFT) == 'a' && hk_to_ascii(0x14, HK_MOD_LCTRL) == 0x01);
    CHECK(hk_to_ascii(0x10, 0) == ',' && hk_to_ascii(0x10, HK_MOD_LSHIFT) == '?');
    CHECK(hk_to_ascii(0x07, 0) == 'D');                                     /* lettres non déplacées */
    CHECK(hk_to_ascii(0x1E, 0) == '&' && hk_to_ascii(0x1E, HK_MOD_LSHIFT) == '1');
    CHECK(hk_to_ascii(0x1F, 0) == '2' && hk_to_ascii(0x24, 0) == '7');      /* é, è : leur chiffre */
    CHECK(hk_to_ascii(0x26, 0) == '9' && hk_to_ascii(0x27, 0) == '0');      /* ç, à */
    CHECK(hk_to_ascii(0x20, 0) == '"' && hk_to_ascii(0x21, 0) == '\'' && hk_to_ascii(0x22, 0) == '(');
    CHECK(hk_to_ascii(0x23, 0) == '-' && hk_to_ascii(0x25, 0) == '_' && hk_to_ascii(0x2D, 0) == ')');
    CHECK(hk_to_ascii(0x2E, 0) == '=' && hk_to_ascii(0x2E, HK_MOD_LSHIFT) == '+');
    CHECK(hk_to_ascii(0x36, 0) == ';' && hk_to_ascii(0x36, HK_MOD_LSHIFT) == '.');
    CHECK(hk_to_ascii(0x37, 0) == ':' && hk_to_ascii(0x37, HK_MOD_LSHIFT) == '/');
    CHECK(hk_to_ascii(0x38, 0) == '!' && hk_to_ascii(0x38, HK_MOD_LSHIFT) == -1);   /* § */
    CHECK(hk_to_ascii(0x34, 0) == -1 && hk_to_ascii(0x34, HK_MOD_LSHIFT) == '%');   /* ù */
    CHECK(hk_to_ascii(0x64, 0) == '<' && hk_to_ascii(0x64, HK_MOD_LSHIFT) == '>');
    CHECK(hk_to_ascii(0x30, 0) == '$' && hk_to_ascii(0x31, 0) == '*' && hk_to_ascii(0x32, 0) == '*');
    CHECK(hk_to_ascii(0x1F, HK_MOD_RALT) == '~' && hk_to_ascii(0x20, HK_MOD_RALT) == '#');   /* AltGr */
    CHECK(hk_to_ascii(0x21, HK_MOD_RALT) == '{' && hk_to_ascii(0x22, HK_MOD_RALT) == '[');
    CHECK(hk_to_ascii(0x23, HK_MOD_RALT) == '|' && hk_to_ascii(0x25, HK_MOD_RALT) == '\\');
    CHECK(hk_to_ascii(0x27, HK_MOD_RALT) == '@' && hk_to_ascii(0x2D, HK_MOD_RALT) == ']');
    CHECK(hk_to_ascii(0x2E, HK_MOD_RALT) == '}' && hk_to_ascii(0x1E, HK_MOD_RALT) == -1);
    CHECK(hk_to_ascii(0x28, 0) == 0x0D && hk_to_ascii(0x2A, 0) == 0x7F && hk_to_ascii(0x58, 0) == 0x0D);
    CHECK(hk_to_ascii(0x3A, 0) == -1);
    hk_set_layout(HK_QWERTY);
    CHECK(hk_to_ascii(0x14, 0) == 'Q' && hk_to_ascii(0x1E, 0) == '1');
    printf("---- hid_keys : %d vérification(s) réussie(s), %d échec(s)\n", passes, failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
