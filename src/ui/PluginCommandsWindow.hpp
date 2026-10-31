#pragma once

struct App;
struct PluginCommand;
class Canvas;

/*
 * Runs a plugin command on the open note, as its button does. When it
 * fails, editorUi.pluginError says why, and whether the plugin was
 * turned off. Returns false then
 */
bool RunPluginCommand(App& app, const PluginCommand& command);

/*
 * The commands running plugins registered, grouped by plugin, as buttons
 * that run them on the open note. Opens against the right edge, like a
 * sidebar, while editorUi.showPluginCommands is set
 */
void DrawPluginCommandsWindow(App& app, const Canvas& canvas);
