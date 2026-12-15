#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include "logger.h"

std::string DataFile(const char* name) {
    const char* base = std::getenv("LOCALAPPDATA");
    const std::string dir = std::string(base ? base : ".") + "\\CoralOverlay";
    CreateDirectoryA(dir.c_str(), nullptr);
    return dir + "\\" + name;
}

void Log(const std::string& line) {
    OutputDebugStringA((line + "\n").c_str());
    FILE* f = nullptr;
    if (fopen_s(&f, DataFile("overlay.log").c_str(), "a") != 0 || !f) return;
    fprintf(f, "%s\n", line.c_str());
    fclose(f);
}
