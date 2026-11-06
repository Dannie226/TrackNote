# TrackNote Plugin Format

This document is for anyone writing a TrackNote plugin. It covers how a
plugin is laid out on disk and what goes in its `plugin.json`. The Lua
functions plugins call are in [PluginApi.md](PluginApi.md).

Plugins are written in Lua 5.4 and run in a sandbox: they can't read or
write files, run programs, or load compiled code. A plugin that errors is
turned off with a message, and the rest of the app keeps running.

## Where plugins live

Each plugin is one folder inside the TrackNote plugins folder:

| OS | Plugins folder |
|---|---|
| Windows | `%APPDATA%\TrackNote\plugins` |
| macOS | `~/Library/Application Support/TrackNote/plugins` |
| Linux | `$XDG_DATA_HOME/TrackNote/plugins`, or `~/.local/share/TrackNote/plugins` |

To install a plugin, open **Installed Plugins** from the sidebar, press
**Open folder**, drag the plugin's folder into the folder that opens, and
press **Reload**.

TrackNote reads the plugins when it starts, and on Reload. While writing
a plugin, the
`TRACKNOTE_PLUGINS` environment variable can point TrackNote at another
folder instead, like this repository's `plugins/examples`.

## Folder layout

```
plugins/
  shape-stamps/
    plugin.json    required: describes the plugin
    main.lua       required: runs when the plugin loads
    stars.lua      any other Lua files the plugin uses
```

The folder's name doesn't matter, but naming it after the plugin's `id`
keeps things easy to find.

## plugin.json

A UTF-8 JSON file holding one object:

```json
{
  "id": "shape-stamps",
  "name": "Shape Stamps",
  "version": "1.0.0",
  "apiVersion": 1,
  "main": "main.lua",
  "author": "Team 3",
  "description": "Adds star and arrow stamps to the canvas.",
  "homepage": "https://example.com/shape-stamps",
  "dependencies": {
    "geometry-utils": ">=1.2.0"
  }
}
```

### Fields

| Field | Required | Type | What it is |
|---|---|---|---|
| `id` | yes | string | The plugin's unique name. Other plugins use it to depend on this one. Never change it once released |
| `name` | yes | string | The name shown in the app |
| `version` | yes | string | This release's version, see [Versions](#versions) |
| `apiVersion` | yes | whole number | The TrackNote plugin API this plugin was written for. Currently `1` |
| `main` | no | string | The Lua file that runs when the plugin loads. Defaults to `main.lua` |
| `author` | no | string | Who made the plugin |
| `description` | no | string | One or two sentences shown in the plugin list |
| `homepage` | no | string | A link for docs or support |
| `dependencies` | no | object | Other plugins this one needs, see [Dependencies](#dependencies) |

### Rules for each field

- **`id`**: 3 to 64 characters. Lowercase letters, digits and `-` only.
  Starts with a letter and doesn't end with `-`. For example `shape-stamps`
  or `latex2`. Two installed plugins can't share an id.
- **`name`**: 1 to 64 characters.
- **`description`**: at most 280 characters.
- **`author`**: at most 64 characters.
- **`main`**: a path to a `.lua` file inside the plugin's folder, using `/`
  between folders (not `\`). It can't start with `/`, and can't contain a
  drive letter or any other `:`, `..`, or an empty folder name (`//`).
- **`homepage`**: a web link starting with `https://` or `http://`.
- **`apiVersion`**: TrackNote refuses a plugin whose `apiVersion` is newer
  than the app supports, and says to update TrackNote.

Fields TrackNote doesn't know are ignored, with a warning in case one is a
typo.

## Versions

A version is three whole numbers separated by dots,
`MAJOR.MINOR.PATCH`, like `1.4.2`. When releasing a new version:

- Raise **MAJOR** when a change could break plugins that depend on yours
  (`1.4.2` to `2.0.0`)
- Raise **MINOR** when adding something without breaking anything
  (`1.4.2` to `1.5.0`)
- Raise **PATCH** for fixes (`1.4.2` to `1.4.3`)

Numbers don't have leading zeros (`1.2.0`, not `1.02.0`), and each is at
most 9 digits. Pre-release tags like `1.0.0-beta` aren't supported.

## Dependencies

`dependencies` maps another plugin's `id` to the versions of it that work
with yours:

| Range | Matches | Example |
|---|---|---|
| `*` | any version | `*` |
| `1.2.0` | exactly that version | only `1.2.0` |
| `>=1.2.0` | that version or newer | `1.2.0`, `1.9.0`, `3.0.0` |
| `^1.2.0` | that version or newer, same MAJOR | `1.2.0`, `1.9.0`, not `2.0.0` |

`^` is usually the right choice: it allows fixes and additions but not
breaking changes. For a `0.x` version, `^` keeps the MINOR the same too,
since `0.x` versions may break things at any release (`^0.3.1` matches
`0.3.5` but not `0.4.0`).

TrackNote loads a plugin's dependencies before the plugin itself. A plugin
doesn't load, with a message saying why, when:

- a dependency isn't installed
- no installed version of a dependency matches the range
- a dependency failed to load
- plugins depend on each other in a loop (A needs B, B needs A)

Only the plugins affected are turned off. Everything else still loads.
