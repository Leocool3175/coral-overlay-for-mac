#pragma once
#include <windows.h>
#include <vector>

namespace Input {
    enum class Mode {
        Ignore,
        Game,
        Menu,
    };
    void Attach(HWND hwnd);
    bool Detach();
    bool Busy();
    void SetMode(Mode mode, int overlayKey, bool capturing);

    struct State {
        float x = 0, y = 0;
        bool down = false;
        bool pressed = false;
        bool released = false;
        std::vector<int> keys;
    };
    State Take();
    void SyncMouse(HWND hwnd);
}
