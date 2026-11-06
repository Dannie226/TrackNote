-- Broken on purpose, but only once a command runs: this loads fine and
-- shows as running. A failed command is reported and the plugin keeps
-- running, flagged as having errors. A command that runs too long turns
-- the plugin off, since it may have been left half done

tracknote.commands.register("Throw an error", function()
    error("this command always fails", 0)
end)

tracknote.commands.register("Run forever", function()
    while true do
    end
end)
