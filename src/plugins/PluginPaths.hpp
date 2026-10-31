#pragma once

#include <string>

/*
 * The folder TrackNote loads plugins from, as UTF-8. The TRACKNOTE_PLUGINS
 * environment variable picks another folder, for trying plugins out.
 * Otherwise it's the user's app data folder:
 *   Windows  %APPDATA%\TrackNote\plugins
 *   macOS    ~/Library/Application Support/TrackNote/plugins
 *   Linux    $XDG_DATA_HOME/TrackNote/plugins, or
 *            ~/.local/share/TrackNote/plugins
 * Empty when there's no home or app data folder to put it in
 */
std::string DefaultPluginsFolder();
