#include "frame.h"
#include "config.h"
#include "draw.h"
#include "game.h"
#include "input.h"
#include "java.h"
#include "logger.h"
#include "menu.h"
#include "overlay.h"

namespace Frame {
    namespace {
        const HANDLE g_stopped = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        bool g_windowReleased = false;

        void Stop(JNIEnv* env) {
            Menu::OnClosed();
            Overlay::Close();
            Draw::Release();
            g_windowReleased = Input::Detach();
            Game::Release(env);
            Java::Release();
            SetEvent(g_stopped);
        }
    }

    bool WaitStopped(DWORD ms) { return WaitForSingleObject(g_stopped, ms) == WAIT_OBJECT_0; }
    bool WindowReleased() { return g_windowReleased; }

    void OnFrame(HDC dc) {
        if (WaitStopped(0)) return;
        const HWND hwnd = WindowFromDC(dc);
        RECT rect{};
        if (!hwnd || !IsWindowVisible(hwnd) || !GetClientRect(hwnd, &rect) || rect.right < 64 || rect.bottom < 64) return;
        JNIEnv* env = Java::CurrentEnv();
        if (!env || env->PushLocalFrame(32) != JNI_OK) return;

        Input::Attach(hwnd);
        Game::Screen screen = Game::CurrentScreen(env);
        const Input::State input = Input::Take();

        for (int vk : input.keys) {
            if (screen == Game::Screen::Menu && Menu::OnKey(vk)) continue;
            if (vk == VK_OEM_PERIOD || vk == VK_DECIMAL) {
                if (screen == Game::Screen::Menu) Game::CloseScreen(env);
                else if (screen == Game::Screen::None) Game::OpenMenu(env);
                screen = Game::CurrentScreen(env);
            } else if (vk == Config::Get().key && screen == Game::Screen::None) {
                Overlay::Toggle(env);
            }
        }

        static bool menuWasOpen = false;
        const bool menuOpen = screen == Game::Screen::Menu;
        if (menuOpen && !menuWasOpen) {
            Input::SyncMouse(hwnd);
            Menu::OnOpened();
        } else if (!menuOpen && menuWasOpen) {
            Menu::OnClosed();
        }

        Overlay::Update(env);

        const bool showTable = Overlay::IsOpen() && (screen == Game::Screen::None || screen == Game::Screen::Chat);
        if ((menuOpen || showTable) && Draw::Begin(rect.right, rect.bottom)) {
            if (menuOpen) Menu::Draw(env, menuWasOpen ? input : Input::State{});
            else Overlay::DrawTable();
            Draw::End();
        }
        menuWasOpen = menuOpen;

        if (Menu::UnloadRequested()) {
            Stop(env);
            Java::ClearException(env);
            env->PopLocalFrame(nullptr);
            return;
        }

        Input::SetMode(menuOpen ? Input::Mode::Menu : screen == Game::Screen::None ? Input::Mode::Game : Input::Mode::Ignore,
            Config::Get().key, menuOpen && Menu::IsCapturingKey());
        Java::ClearException(env);
        env->PopLocalFrame(nullptr);
    }
}
