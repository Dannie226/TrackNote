#pragma once

#include <string>

/*
 * Turns a note title into something safe to use as a file name.
 * Anything but ASCII letters, digits, spaces, '-' and '_' becomes '_',
 * and a title with nothing usable in it gives "note"
 */
std::string SafeFileName(const std::string& title);

/*
 * folder/name+extension, or folder/name (2)+extension and up when
 * that file already exists, so an export never overwrites anything.
 * The extension includes its dot. An empty folder means the current one
 */
std::string UniquePath(const std::string& folder, const std::string& name,
                       const std::string& extension);
