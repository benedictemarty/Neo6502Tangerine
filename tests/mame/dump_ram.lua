-- SPDX-License-Identifier: EUPL-1.2
-- Dump $0000-MT_DUMP_END (défaut $03FF) de MAME mt65 après 2 s émulées (1 500 000 cycles à 750 kHz).
-- MAME remplit la RAM vidéo au hasard au démarrage (video_start) ; mt_host la met à zéro.
-- Le script est exécuté après video_start et avant la première instruction : on remet à zéro ici.
local done = false
local last = tonumber(os.getenv("MT_DUMP_END") or "0x3FF")
local at = tonumber(os.getenv("MT_DUMP_AT") or "2")   -- secondes émulées avant la lecture
local cpu = manager.machine.devices[":maincpu"]
local sp = cpu.spaces["program"]
io.stderr:write(string.format("dump_ram.lua: chargé à t=%s, cycles=%s\n",
    tostring(manager.machine.time.seconds), tostring(cpu.state["CURPC"] and cpu.state["CURPC"].value)))
-- MT_NO_CLEAR : pas de remise à zéro (un instantané chargé par -dump fournit la RAM vidéo).
if not os.getenv("MT_NO_CLEAR") then
    for a = 0x200, last do sp:write_u8(a, 0) end
end
emu.register_frame_done(function()
    if done or manager.machine.time:as_double() < at then return end
    done = true
    local f = io.open(os.getenv("MT_DUMP"), "wb")
    for a = 0, last do f:write(string.char(sp:read_u8(a))) end
    f:close()
    -- MT_DUMP2 : seconde plage MT_DUMP2_START-MT_DUMP2_END (ex. RAM de la Colour VDU)
    if os.getenv("MT_DUMP2") then
        local g2 = io.open(os.getenv("MT_DUMP2"), "wb")
        for a = tonumber(os.getenv("MT_DUMP2_START")), tonumber(os.getenv("MT_DUMP2_END")) do
            g2:write(string.char(sp:read_u8(a)))
        end
        g2:close()
    end
    -- Instant exact de la lecture, en cycles de 750 kHz (MAME lit à la fin de la première trame après 2 s).
    local g = io.open(os.getenv("MT_DUMP") .. ".cycles", "w")
    g:write(string.format("%.0f\n", manager.machine.time:as_double() * 750000))
    g:close()
    manager.machine:exit()
end)
