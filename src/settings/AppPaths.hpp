#pragma once

#include <string>

/*
 * The user's TrackNote folder, as UTF-8. Plugins and settings files go in
 * it, for TrackNote and the absolute tracking app alike:
 *   Windows  %APPDATA%\TrackNote
 *   macOS    ~/Library/Application Support/TrackNote
 *   Linux    $XDG_DATA_HOME/TrackNote, or ~/.local/share/TrackNote
 * Empty when there's no home or app data folder to put it in
 */
std::string AppDataFolder();

/*
 * An environment variable as UTF-8, empty when it isn't set. On Windows
 * it's read as UTF-16, since getenv mangles names outside the code page
 */
std::string EnvironmentPath(const char* name);
