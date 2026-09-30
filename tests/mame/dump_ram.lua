-- SPDX-License-Identifier: EUPL-1.2
-- Dump $0000-MT_DUMP_END (défaut $03FF) de MAME mt65 après 2 s émulées (1 500 000 cycles à 750 kHz).
-- MAME remplit la RAM vidéo au hasard au démarrage (video_start) ; mt_host la met à zéro.
-- Le script est exécuté après video_start et avant la première instruction : on remet à zéro ici.
local done = false
local last = tonumber(os.getenv("MT_DUMP_END") or "0x3FF")
local cpu = manager.machine.devices[":maincpu"]
local sp = cpu.spaces["program"]
io.stderr:write(string.format("dump_ram.lua: chargé à t=%s, cycles=%s\n",
    tostring(manager.machine.time.seconds), tostring(cpu.state["CURPC"] and cpu.state["CURPC"].value)))
for a = 0x200, last do sp:write_u8(a, 0) end
emu.register_frame_done(function()
    if done or manager.machine.time.seconds < 2 then return end
    done = true
    local f = io.open(os.getenv("MT_DUMP"), "wb")
    for a = 0, last do f:write(string.char(sp:read_u8(a))) end
    f:close()
    manager.machine:exit()
end)
