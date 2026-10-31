# TrackNote Plugin API

This is the reference for the Lua functions a TrackNote plugin can call.
[PluginFormat.md](PluginFormat.md) covers how to lay out a plugin and
write its `plugin.json`. This document describes plugin API version 1
(`"apiVersion": 1`).

## A first plugin

`plugins/hello-box/plugin.json`:

```json
{
  "id": "hello-box",
  "name": "Hello Box",
  "version": "1.0.0",
  "apiVersion": 1
}
```

`plugins/hello-box/main.lua`:

```lua
tracknote.commands.register("Draw a box here", function()
    local x, y = tracknote.canvas.viewCenter()
    tracknote.canvas.addShape{kind = "rectangle", x = x, y = y,
                              width = 120, height = 80}
end)
```

## How a plugin runs

1. When TrackNote starts, it runs each plugin's main file once, after the
   plugins it depends on. This is where a plugin registers its commands.
2. After that, the plugin's code only runs when someone uses one of its
   commands, or when another plugin calls a function it shares.

Each plugin runs in its own Lua 5.4 sandbox. Plugins can't see each other's
globals, so two plugins can use the same names.

## What the sandbox has

| Available | Not available |
|---|---|
| Lua's core functions (`pairs`, `pcall`, `setmetatable`, ...) | `io`, `package`, `debug` |
| `string` (except `string.dump`), `table`, `math`, `utf8`, `coroutine` | `dofile`, `loadfile`, `collectgarbage` |
| `os.time`, `os.clock`, `os.date`, `os.difftime` | The rest of `os` (`os.execute`, `os.remove`, ...) |
| `load`, for source code text only | Loading bytecode or compiled C modules |
| `require`, for the plugin's own files | `require` of anything outside the plugin |
| `print` and `tracknote.log`, both to TrackNote's log | |

### Limits

| Limit | Value | What happens |
|---|---|---|
| Running the main file | 1 second | The plugin is turned off |
| Running one command | 250 ms | The plugin is turned off |
| Memory | 32 MB per plugin | The plugin is turned off |

`pcall` can't get around a limit. A plugin that's turned off stays off
until TrackNote restarts, and its problem shows in the plugin list.

An error in a command is different. It's shown with the command's name,
and the plugin keeps running.

## Your own files: `require`

```lua
local stars = require("stars")     -- stars.lua in the plugin's folder
local util  = require("lib.util")  -- lib/util.lua
```

Module names are letters, digits, `_` and `-`, with `.` between folders.
Each file runs once. Later `require`s of it return the same value. A file
that returns nothing gives `true`. Two files that `require` each other
cause an error.

## Sharing code with other plugins: `tracknote.plugin`

A plugin shares code by returning a table from its main file:

```lua
-- geometry-utils/main.lua
return {
    rotate = function(points, degrees) ... end,
    version = "1.2.0",
}
```

Another plugin lists it in `dependencies`, then asks for it:

```lua
-- in plugin.json: "dependencies": { "geometry-utils": "^1.2.0" }
local geo = tracknote.plugin("geometry-utils")
local turned = geo.rotate(points, 90)
```

`tracknote.plugin` only works for plugins listed in your `dependencies`.
Plugins live in separate sandboxes, so what passes between them is a copy:

- Numbers, strings, booleans, `nil`, and tables of these are copied.
- Functions in the shared table become functions you can call. Their
  arguments and results are copied the same way.
- Functions can't be passed as arguments or returned as results. Neither
  can tables that contain themselves or nest more than 32 deep.
- Changing a copied table doesn't change the original.
- A call into another plugin shares your time limit.

## `tracknote`

| Field | Value |
|---|---|
| `tracknote.apiVersion` | The plugin API version TrackNote supports, `1` |
| `tracknote.id` | Your plugin's `id` |
| `tracknote.version` | Your plugin's `version` |

### `tracknote.log(...)`

Writes its arguments to TrackNote's log, separated by spaces. `print`
does the same.

### `tracknote.commands.register(name, fn)`

Adds a command named `name` that calls `fn()`. Commands can only be
registered while the main file runs. A plugin can have up to 50, and names
are 1 to 64 characters, unique within the plugin.

Commands are listed in the editor's Plugin commands panel, opened with
the **Plugins** button, grouped under each plugin's name. Everything one
command changes on the canvas is a single undo step.

## `tracknote.canvas`

These work on the note that's open. Positions are canvas coordinates.
`addStroke` and `addShape` draw on the current page's active layer, and
raise an error if no note is open or that layer is hidden.

Unknown fields cause an error, so a typo like `widht` is caught instead of
ignored.

Colors are written as `0xRRGGBB` numbers or `"#RRGGBB"` strings, like
`0xFF8800` or `"#FF8800"`.

### `tracknote.canvas.addStroke{...}`

Draws a stroke through the points.

| Field | Default | What it is |
|---|---|---|
| `points` | required | 1 to 10000 points, each `{x, y}` or `{x = .., y = ..}` |
| `tool` | `"pen"` | `"pen"`, `"pencil"`, `"brush"` or `"highlighter"` |
| `width` | `2` | 0.1 to 500 |
| `color` | `0x000000` | The stroke's color |
| `opacity` | `1` | 0 to 1 |

```lua
tracknote.canvas.addStroke{
    points = {{0, 0}, {50, 20}, {100, 0}},
    tool = "brush", width = 6, color = "#2563EB",
}
```

### `tracknote.canvas.addShape{...}`

Places a shape, centered on `x`, `y`.

| Field | Default | What it is |
|---|---|---|
| `kind` | required | `"rectangle"`, `"square"`, `"ellipse"`, `"circle"`, `"triangle"`, `"polygon"`, `"star"` or `"arrow"` |
| `x`, `y` | required | The shape's center |
| `width`, `height` | `100` | 0.1 to 1000000. Squares and circles use `width` for both |
| `rotation` | `0` | Degrees clockwise |
| `points` | `5` | Polygon sides or star points, 3 to 64 |
| `innerRatio` | `0.5` | A star's inner radius as a part of its outer, 0.05 to 0.95 |
| `direction` | `"right"` | Arrows: `"up"`, `"down"`, `"left"` or `"right"` |
| `borderColor` | `0x000000` | The outline's color |
| `borderWidth` | `2` | 0 to 100. 0 leaves only the fill |
| `filled` | `false` | Whether the inside is filled |
| `fillColor` | `0xBFDBFE` | The fill's color |

```lua
tracknote.canvas.addShape{kind = "star", x = 0, y = 0, width = 80,
                          points = 6, filled = true, fillColor = 0xFACC15}
```

### `tracknote.canvas.selectionBounds()`

Returns the box around what's selected, as `{x0 = .., y0 = .., x1 = ..,
y1 = ..}`, or `nil` when nothing is.

### `tracknote.canvas.viewCenter()`

Returns `x, y` for the middle of what's on screen, or `nil` when no note
is open.
