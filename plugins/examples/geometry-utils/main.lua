-- Point helpers for other plugins. This plugin draws nothing itself: it
-- returns a table of functions, which plugins that list "geometry-utils"
-- in their dependencies get with tracknote.plugin("geometry-utils").
-- Points are {x, y} tables, in canvas coordinates

local geometry = {}

-- n points evenly around a circle, starting at the top
function geometry.circle(cx, cy, radius, n)
    local points = {}
    for i = 0, n - 1 do
        local angle = -math.pi / 2 + i * 2 * math.pi / n
        points[#points + 1] = {cx + radius * math.cos(angle),
                               cy + radius * math.sin(angle)}
    end
    return points
end

-- The same points with the first repeated at the end, so a stroke
-- through them closes up
function geometry.closed(points)
    local copy = {}
    for i, point in ipairs(points) do
        copy[i] = {point[1], point[2]}
    end
    if #copy > 0 then
        copy[#copy + 1] = {copy[1][1], copy[1][2]}
    end
    return copy
end

-- A spiral out from the center, spacing apart on each turn
function geometry.spiral(cx, cy, turns, spacing)
    local points = {}
    local perTurn = 48
    for i = 0, math.floor(turns * perTurn) do
        local angle = i / perTurn * 2 * math.pi
        local radius = spacing * i / perTurn
        points[#points + 1] = {cx + radius * math.cos(angle),
                               cy + radius * math.sin(angle)}
    end
    return points
end

-- A closed outline of the box from x0, y0 to x1, y1, grown by pad
function geometry.boxOutline(x0, y0, x1, y1, pad)
    pad = pad or 0
    local left, top = math.min(x0, x1) - pad, math.min(y0, y1) - pad
    local right, bottom = math.max(x0, x1) + pad, math.max(y0, y1) + pad
    return {{left, top}, {right, top}, {right, bottom}, {left, bottom},
            {left, top}}
end

return geometry
