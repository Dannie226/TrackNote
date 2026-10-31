-- Broken on purpose: plugins run in a sandbox with no io, os.execute,
-- package or debug, so they can't read files or run programs.
-- io is nil here, and indexing it is an error
local file = io.open("secrets.txt")
