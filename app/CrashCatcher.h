// Joy Con HUB - writes a last note into the report when the app crashes.
#pragma once

#include <cstdio>

// The notes go into this file from now on. nullptr = nowhere.
void SetCrashFile(std::FILE* File);
