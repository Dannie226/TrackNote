-- Example plugin: stamps shapes onto the open note, around the middle of
-- the screen. It shows each part of the plugin API:
--   tracknote.plugin  the point helpers from geometry-utils
--   require           palette.lua, a file in this plugin's folder
--   commands          each stamp is one command, and one undo step

local geometry = tracknote.plugin("geometry-utils")
local palette = require("palette")
local canvas = tracknote.canvas

local function viewCenter()
    local x, y = canvas.viewCenter()
    if not x then
        error("open a note first", 0)
    end
    return x, y
end

tracknote.commands.register("Stamp a star", function()
    local x, y = viewCenter()
    canvas.addShape{kind = "star", x = x, y = y, width = 120, points = 5,
                    filled = true, fillColor = palette.gold,
                    borderColor = palette.ink}
end)

tracknote.commands.register("Draw a hexagon", function()
    local x, y = viewCenter()
    canvas.addStroke{points = geometry.closed(geometry.circle(x, y, 60, 6)),
                     width = 3, color = palette.blue}
end)

tracknote.commands.register("Draw a spiral", function()
    local x, y = viewCenter()
    canvas.addStroke{points = geometry.spiral(x, y, 4, 18), tool = "brush",
                     width = 4, color = palette.purple}
end)

-- Three strokes, but undo takes them all away at once
tracknote.commands.register("Draw a target", function()
    local x, y = viewCenter()
    for ring, radius in ipairs({20, 40, 60}) do
        canvas.addStroke{
            points = geometry.closed(geometry.circle(x, y, radius, 48)),
            width = 3,
            color = ring % 2 == 1 and palette.red or palette.ink,
        }
    end
end)

tracknote.commands.register("Outline the selection", function()
    local box = canvas.selectionBounds()
    if not box then
        error("select something with the lasso first", 0)
    end
    canvas.addStroke{
        points = geometry.boxOutline(box.x0, box.y0, box.x1, box.y1, 12),
        tool = "highlighter", width = 10, color = palette.gold,
        opacity = 0.6,
    }
end)

tracknote.log("ready")
