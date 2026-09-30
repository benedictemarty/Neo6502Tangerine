-- SPDX-License-Identifier: EUPL-1.2
-- Journal des écritures $BC00-$BC03 (cartes son Bulldog) : cycle (750 kHz), adresse, valeur -> MT_AYLOG.
local sp = manager.machine.devices[":maincpu"].spaces["program"]
local f = io.open(os.getenv("MT_AYLOG"), "w")
local tap = sp:install_write_tap(0xBC00, 0xBC03, "aylog", function(offset, data, mask)
    f:write(string.format("%.0f %04X %02X\n", manager.machine.time:as_double() * 750000, offset, data & 0xFF))
end)
emu.register_stop(function() f:close() end)
