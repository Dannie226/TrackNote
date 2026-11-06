#pragma once

#include <string>

/*
 * Shows the folder in the system's file manager: Explorer, Finder, or
 * whatever xdg-open picks on Linux. folder is UTF-8. Returns false when
 * the file manager couldn't be started
 */
bool OpenInFileManager(const std::string& folder);
