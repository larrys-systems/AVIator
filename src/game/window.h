#pragma once
#include <windows.h>
#include <cwchar>

namespace game {

// The game's window: the largest visible one of this process. Looked for again every 5 seconds. Null if there is none.
inline HWND gameWindow() {
    static HWND w = nullptr;
    static DWORD next = 0;
    const DWORD now = GetTickCount();
    if (w && IsWindow(w) && int(now - next) < 0) return w;
    next = now + 5000;
    struct Best {
        HWND h;
        long area;
    } best{nullptr, 0};
    EnumWindows(
        [](HWND h, LPARAM p) -> BOOL {
            DWORD pid = 0;
            GetWindowThreadProcessId(h, &pid);
            wchar_t c[64] = L"";
            if (pid != GetCurrentProcessId() || !IsWindowVisible(h) || !GetClassNameW(h, c, 64) ||
                !wcscmp(c, L"ConsoleWindowClass") || !wcscmp(c, L"ViceHookOverlay"))
                return TRUE;
            RECT r{};
            GetClientRect(h, &r);
            const long a = r.right * r.bottom;
            auto* b = reinterpret_cast<Best*>(p);
            if (a > b->area) *b = {h, a};
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&best));
    return w = best.h;
}

}  // namespace game
