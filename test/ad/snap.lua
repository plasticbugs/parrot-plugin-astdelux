-- snap.lua: MAME's picture of a vector game, for adcompare.sh. Through
-- dump.lua's MC_TRACE hook (it returns dump.lua's frame and stop calls, as
-- the kit's trace.lua and sound.lua do). A vector screen has no bitmap for
-- screen:pixels() (dump.lua's .pix comes out as noise), so this takes
-- MAME's own snapshot, which draws the vectors, every MC_SNAP_EVERY frames
-- into MC_SNAP_DIR/mameNNNNN.png.
local dir = assert(os.getenv("MC_SNAP_DIR"), "MC_SNAP_DIR")
local every = tonumber(os.getenv("MC_SNAP_EVERY") or "60")
local screen = manager.machine.screens[":screen"]
local T = {}
function T.frame(n)
  if n > 0 and n % every == 0 then
    screen:snapshot(string.format("%s/mame%05d.png", dir, n))
  end
end
function T.stop() end
return T
