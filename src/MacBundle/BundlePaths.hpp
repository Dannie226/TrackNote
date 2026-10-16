#pragma once

#include <filesystem>

/**
 * Folders inside TrackNote.app, found from the running executable so the
 * app works wherever it's installed. macOS only
 */
namespace MacBundle {

// Contents/MacOS: TrackNote and AbsTrackGui. Empty if it can't be found
std::filesystem::path ExecutableDir();

// Contents/Resources: the assets folder
std::filesystem::path ResourcesDir();

} // namespace MacBundle
