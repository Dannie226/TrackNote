//
// Created by mt917 on 10/16/2026.
//

#ifndef TRACKNOTE_WINDOWSPACAKAGE_H
#define TRACKNOTE_WINDOWSPACAKAGE_H
#pragma once
#include <windows.h>
#include <filesystem>

namespace AppPaths {
// The folder TrackNote.exe lives in, wherever it was launched from
std::filesystem::path ExeDir();
// Settings and other app-owned files: %APPDATA%\TrackNote
std::filesystem::path DataDir();
// Where notes go by default: Documents\TrackNote
std::filesystem::path NotesDir();
}

#endif //TRACKNOTE_WINDOWSPACAKAGE_H