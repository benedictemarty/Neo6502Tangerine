/* SPDX-License-Identifier: EUPL-1.2 */
/* Clavier USB (TinyUSB hôte, protocole boot) -> kbd_raw_key_down() en ASCII. */
#include <string.h>

#include "tusb.h"
#include "hid_keys.h"

extern void kbd_raw_key_down(int code);
extern bool hid_raw_key_down(uint8_t keycode);     /* true : touche prise par le firmware (menu, reset) */

static uint8_t prev_keys[CFG_TUH_DEVICE_MAX + 1][CFG_TUH_HID][6];

void tuh_hid_mount_cb(uint8_t dev_addr, uint8_t instance, uint8_t const *desc_report, uint16_t desc_len)
{
    (void)desc_report;
    (void)desc_len;
    if (tuh_hid_interface_protocol(dev_addr, instance) == HID_ITF_PROTOCOL_KEYBOARD) {
        if (dev_addr <= CFG_TUH_DEVICE_MAX && instance < CFG_TUH_HID)
            memset(prev_keys[dev_addr][instance], 0, 6);
        tuh_hid_receive_report(dev_addr, instance);
    }
}

void tuh_hid_umount_cb(uint8_t dev_addr, uint8_t instance)
{
    (void)dev_addr;
    (void)instance;
}

void tuh_hid_report_received_cb(uint8_t dev_addr, uint8_t instance, uint8_t const *report, uint16_t len)
{
    if (tuh_hid_interface_protocol(dev_addr, instance) == HID_ITF_PROTOCOL_KEYBOARD &&
        len >= sizeof(hid_keyboard_report_t) && dev_addr <= CFG_TUH_DEVICE_MAX && instance < CFG_TUH_HID) {
        const hid_keyboard_report_t *r = (const hid_keyboard_report_t *)report;
        uint8_t raw[6];
        int n = hk_new_raw(prev_keys[dev_addr][instance], r->keycode, raw);
        for (int i = 0; i < n; i++) {
            if (hid_raw_key_down(raw[i]))
                continue;
            int c = hk_to_ascii(raw[i], r->modifier);
            if (c >= 0)
                kbd_raw_key_down(c);
        }
        memcpy(prev_keys[dev_addr][instance], r->keycode, 6);
    }
    tuh_hid_receive_report(dev_addr, instance);
}
