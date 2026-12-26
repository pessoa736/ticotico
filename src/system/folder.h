#pragma once

// Where a desktop keeps the program's files: the platform's folder for the data
// of applications, with one of the program's own inside. The path ends in a
// separator, is in UTF-8, and is there once this returns.
//
// Up to 26 December 2026 the studio used TIC-80's own folder. The first run
// that finds no folder of its own copies that one, and never touches it again.
// The players, with no editors, go on using it: a game is not what decides that
// a folder is copied, nor what makes one the studio would then find.
const char* folder_desktop(void);

// The folder to use, of the program's own and the older one: `own` if it is
// there, after copying `old` into it if it is not. A copy that fails leaves
// nothing behind and answers `old`, so the files are never out of sight, and
// the next run tries again.
const char* folder_adopt(const char* own, const char* old);
