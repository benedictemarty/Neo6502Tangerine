/* SPDX-License-Identifier: EUPL-1.2 */
#include "hid_keys.h"

#include <stdbool.h>

/* Codes HID 0x1E-0x38 (chiffres et ponctuation), sans puis avec Maj, QWERTY US. */
static const char punct[][2] = {
    {'1','!'}, {'2','@'}, {'3','#'}, {'4','$'}, {'5','%'}, {'6','^'}, {'7','&'}, {'8','*'},
    {'9','('}, {'0',')'}, {0x0D,0x0D}, {0x1B,0x1B}, {0x7F,0x7F}, {0x09,0x09}, {' ',' '},
    {'-','_'}, {'=','+'}, {'[','{'}, {']','}'}, {'\\','|'}, {0,0}, {';',':'}, {'\'','"'},
    {'`','~'}, {',','<'}, {'.','>'}, {'/','?'},
};

/* AZERTY français : codes HID 0x1E-0x38 sans Maj, avec Maj, avec AltGr (0 : rien). */
static const char azerty[][3] = {
    {'&','1',0}, {'2','2','~'}, {'"','3','#'}, {'\'','4','{'}, {'(','5','['}, {'-','6','|'}, {'7','7','`'},
    {'_','8','\\'}, {'9','9','^'}, {'0','0','@'}, {0x0D,0x0D,0}, {0x1B,0x1B,0}, {0x7F,0x7F,0}, {0x09,0x09,0},
    {' ',' ',0}, {')',0,']'}, {'=','+','}'}, {'^',0,0}, {'$',0,0}, {'*',0,0}, {'*',0,0}, {'M','m',0},
    {0,'%',0}, {0,0,0}, {';','.',0}, {':','/',0}, {'!',0,0},
};

static int layout = HK_QWERTY;

void hk_set_layout(int l) { layout = l == HK_AZERTY ? HK_AZERTY : HK_QWERTY; }
int  hk_layout(void) { return layout; }

static int letter(int c, bool shift, bool ctrl)
{
    if (ctrl) return c & 0x1F;
    return shift ? c | 0x20 : c;
}

static int to_azerty(uint8_t keycode, bool shift, bool ctrl, bool altgr)
{
    switch (keycode) {                                      /* lettres déplacées */
    case 0x14: return letter('A', shift, ctrl);             /* position Q */
    case 0x1A: return letter('Z', shift, ctrl);             /* position W */
    case 0x04: return letter('Q', shift, ctrl);             /* position A */
    case 0x1D: return letter('W', shift, ctrl);             /* position Z */
    case 0x33: return letter('M', shift, ctrl);             /* position ; */
    case 0x10: return shift ? '?' : ',';                    /* position M */
    case 0x64: return shift ? '>' : '<';                    /* touche ISO à gauche de W */
    default: break;
    }
    if (keycode >= 0x04 && keycode <= 0x1D) return letter('A' + (keycode - 0x04), shift, ctrl);
    if (keycode >= 0x1E && keycode <= 0x38) {
        int c = azerty[keycode - 0x1E][altgr ? 2 : shift ? 1 : 0];
        return c ? c : -1;
    }
    if (keycode == 0x58) return 0x0D;
    return -1;
}

int hk_to_ascii(uint8_t keycode, uint8_t modifiers)
{
    bool shift = modifiers & (HK_MOD_LSHIFT | HK_MOD_RSHIFT);
    bool ctrl  = modifiers & (HK_MOD_LCTRL | HK_MOD_RCTRL);
    if (layout == HK_AZERTY) return to_azerty(keycode, shift, ctrl, modifiers & HK_MOD_RALT);

    if (keycode >= 0x04 && keycode <= 0x1D) {               /* A-Z */
        int c = 'A' + (keycode - 0x04);
        if (ctrl) return c & 0x1F;
        return shift ? c | 0x20 : c;
    }
    if (keycode >= 0x1E && keycode <= 0x38) {
        int c = punct[keycode - 0x1E][shift ? 1 : 0];
        return c ? c : -1;
    }
    if (keycode == 0x58) return 0x0D;                       /* Entrée du pavé numérique */
    return -1;
}

int hk_new_keys(const uint8_t prev[6], const uint8_t cur[6], uint8_t modifiers, uint8_t out[6])
{
    int n = 0;
    for (int i = 0; i < 6; i++) {
        if (cur[i] < 0x04) continue;                        /* aucune touche / erreur de roll-over */
        bool held = false;
        for (int j = 0; j < 6; j++)
            if (prev[j] == cur[i]) held = true;
        if (held) continue;
        int c = hk_to_ascii(cur[i], modifiers);
        if (c >= 0) out[n++] = (uint8_t)c;
    }
    return n;
}

int hk_new_raw(const uint8_t prev[6], const uint8_t cur[6], uint8_t out[6])
{
    int n = 0;
    for (int i = 0; i < 6; i++) {
        if (cur[i] < 0x04) continue;
        bool held = false;
        for (int j = 0; j < 6; j++)
            if (prev[j] == cur[i]) held = true;
        if (!held) out[n++] = cur[i];
    }
    return n;
}
