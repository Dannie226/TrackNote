-- Broken on purpose: each plugin gets 32 MB. This keeps adding to a
-- table until it runs out, and the plugin is turned off
local hoard = {}
for i = 1, math.huge do
    hoard[i] = string.rep("x", 1000) .. i
end
