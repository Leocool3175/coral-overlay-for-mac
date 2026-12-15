#pragma once
#include <windows.h>

namespace Frame {
    void OnFrame(HDC dc);

    bool WaitStopped(DWORD ms);
    bool WindowReleased();
}
