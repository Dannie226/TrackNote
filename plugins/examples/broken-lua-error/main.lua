-- Broken on purpose: indexing nil raises an error while loading, so the
-- plugin is turned off. broken-needs-broken depends on this one
local settings = nil
local size = settings.size
