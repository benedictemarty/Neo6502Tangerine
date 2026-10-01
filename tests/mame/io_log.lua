-- SPDX-License-Identifier: EUPL-1.2
-- Journal des accès $BF00-$BFFF (registres du Microtan, VIA et ACIA de TANEX) : cycle (750 kHz), R|W, adresse,
-- valeur -> MT_IOLOG, jusqu'au cycle MT_IOLOG_END. Même format que mt_host --io-log (recherche de divergences).
local sp = manager.machine.devices[":maincpu"].spaces["program"]
local f = io.open(os.getenv("MT_IOLOG"), "w")
local stop = tonumber(os.getenv("MT_IOLOG_END") or "1e12")
local function now() return manager.machine.time:as_double() * 750000 end
local rtap = sp:install_read_tap(0xBF00, 0xBFFF, "iolog_r", function(offset, data, mask)
    local c = now()
    if c <= stop then f:write(string.format("%.0f R %04X %02X\n", c, offset, data & 0xFF)) end
end)
local wtap = sp:install_write_tap(0xBF00, 0xBFFF, "iolog_w", function(offset, data, mask)
    local c = now()
    if c <= stop then f:write(string.format("%.0f W %04X %02X\n", c, offset, data & 0xFF)) end
end)
emu.register_stop(function() f:close() end)
