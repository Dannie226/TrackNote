# Example plugins

Two working plugins that show the plugin API, and broken ones that show
every way a plugin can fail.

[PluginFormat.md](../../PluginFormat.md) explains the folder layout and
`plugin.json`. [PluginApi.md](../../PluginApi.md) lists the Lua functions.

## Working

- **geometry-utils** shares point helpers (circles, spirals, outlines)
  with other plugins. It draws nothing itself.
- **shape-stamps** depends on geometry-utils. It registers commands that
  stamp shapes around the middle of the screen and outline the lasso
  selection, and loads its colors from `palette.lua` with `require`.

## Broken on purpose

Each `broken-*` folder fails in one way, and the Installed Plugins screen
says why. `tests/ExamplePluginsTests.cpp` checks each one fails for its
own reason, so a new broken example needs adding there too.

| Folder | What's wrong |
|---|---|
| `broken-no-manifest` | No `plugin.json` |
| `broken-bad-json` | `plugin.json` isn't valid JSON (a trailing comma) |
| `broken-missing-fields` | No `name`, and `version` is a number. Also warns about a misspelled field |
| `broken-bad-values` | Right types, wrong values: the `id`, `version`, `main` and `homepage` |
| `broken-api-too-new` | Asks for a plugin API newer than TrackNote has |
| `broken-duplicate-a`, `-b` | Two plugins with one id, so neither loads |
| `broken-missing-dependency` | Needs a plugin that isn't installed |
| `broken-wrong-version` | Needs geometry-utils 2.0.0 or newer |
| `broken-loop-a`, `-b` | Each needs the other |
| `broken-needs-broken` | Needs `broken-lua-error`, which fails when its Lua runs |
| `broken-lua-error` | `main.lua` raises an error |
| `broken-missing-main` | `main` names a file that isn't there |
| `broken-sandbox` | Tries to read a file with `io`, which plugins don't have |
| `broken-load-timeout` | `main.lua` never finishes |
| `broken-out-of-memory` | `main.lua` goes over the memory limit |
| `broken-command` | Loads and runs. One command raises an error, which flags the plugin. The other runs forever, which turns it off |

`broken-load-timeout` uses up its whole time limit, so TrackNote takes
about a second longer to start with this folder loaded.

## Trying them

Point TrackNote at this folder while it starts:

```bash
TRACKNOTE_PLUGINS="$PWD/plugins/examples" ./build/TrackNote
```

```powershell
$env:TRACKNOTE_PLUGINS = "$PWD\plugins\examples"; .\build\TrackNote.exe
```

then open Installed Plugins from the sidebar to see which loaded. To run
the commands, open a note and press **Plugins** in the editor's header:
shape-stamps' and broken-command's commands are listed there.

To try only the working plugins, install them like any other plugin:
open Installed Plugins, press **Open folder**, drag `geometry-utils` and
`shape-stamps` into the folder that opens, and press **Reload**.

`tests/ExamplePluginsTests.cpp` also runs every command against a real
canvas.
