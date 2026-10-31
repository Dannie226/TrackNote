# Example plugins

Two plugins that show the plugin API working together:

- **geometry-utils** shares point helpers (circles, spirals, outlines)
  with other plugins. It draws nothing itself.
- **shape-stamps** depends on geometry-utils. It registers commands that
  stamp shapes around the middle of the screen and outline the lasso
  selection, and loads its colors from `palette.lua` with `require`.

[PluginFormat.md](../../PluginFormat.md) explains the folder layout and
`plugin.json`. [PluginApi.md](../../PluginApi.md) lists the Lua functions.

## Trying them

Either copy both folders into your plugins folder:

| OS | Plugins folder |
|---|---|
| Windows | `%APPDATA%\TrackNote\plugins` |
| macOS | `~/Library/Application Support/TrackNote/plugins` |
| Linux | `~/.local/share/TrackNote/plugins` |

or point TrackNote at this folder while it starts:

```bash
TRACKNOTE_PLUGINS="$PWD/plugins/examples" ./build/TrackNote
```

```powershell
$env:TRACKNOTE_PLUGINS = "$PWD\plugins\examples"; .\build\TrackNote.exe
```

The app loads them when it starts, but doesn't show installed plugins or
their commands yet. Until it does, `tests/ExamplePluginsTests.cpp` loads
both plugins and runs every command against a real canvas.
