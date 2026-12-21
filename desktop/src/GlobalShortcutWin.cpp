// SPDX-License-Identifier: GPL-3.0-or-later
#include "GlobalShortcut.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

namespace {
constexpr int hotkeyId = 0x44d;
bool held(int code) { return (GetAsyncKeyState(code) & 0x8000) != 0; }
constexpr auto windowClass = L"DewtypeDesktopShortcutSink";

LRESULT CALLBACK receiveShortcut(HWND window, UINT message, WPARAM action, LPARAM details)
{
    if (message == WM_NCCREATE) {
        const auto *created = reinterpret_cast<const CREATESTRUCTW *>(details);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(created->lpCreateParams));
    }
    if (message == WM_HOTKEY && action == WPARAM(hotkeyId)) {
        if (auto *owner = reinterpret_cast<GlobalShortcut *>(GetWindowLongPtrW(window, GWLP_USERDATA)))
            owner->nativePress();
        return 0;
    }
    if (message == WM_NCDESTROY) SetWindowLongPtrW(window, GWLP_USERDATA, 0);
    return DefWindowProcW(window, message, action, details);
}

HWND shortcutWindow(GlobalShortcut *owner)
{
    const auto module = GetModuleHandleW(nullptr);
    WNDCLASSW sink{};
    sink.lpfnWndProc = receiveShortcut;
    sink.hInstance = module;
    sink.lpszClassName = windowClass;
    if (!RegisterClassW(&sink) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return nullptr;
    return CreateWindowExW(0, windowClass, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, module, owner);
}
}

GlobalShortcut::GlobalShortcut(bool disabled, QObject *parent)
    : QObject(parent), disabled_(disabled)
{
    timer_.setInterval(24);
    timer_.setTimerType(Qt::PreciseTimer);
    connect(&timer_, &QTimer::timeout, this, [this] {
        // After the OS dispatches our registered shortcut, sample only its
        // three keys until release. There is no global keyboard hook.
        if (!down_ || !held(VK_CONTROL) || !held(VK_MENU) || !held(VK_SPACE)) {
            timer_.stop();
            if (down_) {
                down_ = false;
                emit released();
            }
        }
    });
    if (!disabled_) nativeWindow_ = shortcutWindow(this);
}

GlobalShortcut::~GlobalShortcut()
{
    const auto window = static_cast<HWND>(nativeWindow_);
    if (registered_) UnregisterHotKey(window, hotkeyId);
    if (window) DestroyWindow(window);
}

bool GlobalShortcut::available() const { return !disabled_ && nativeWindow_; }

void GlobalShortcut::toggle()
{
    if (!available()) return;
    const auto window = static_cast<HWND>(nativeWindow_);
    if (registered_) {
        UnregisterHotKey(window, hotkeyId);
        registered_ = false;
        timer_.stop();
        if (down_) { down_ = false; emit interrupted(); }
        status_ = tr("Shortcut off.");
    } else if (RegisterHotKey(window, hotkeyId, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, VK_SPACE)) {
        registered_ = true;
        status_ = tr("Hold Ctrl+Alt+Space to dictate.");
    } else {
        status_ = tr("Ctrl+Alt+Space is unavailable. Use the panel controls.");
    }
    emit changed();
}

void GlobalShortcut::nativePress()
{
    // WM_HOTKEY is the authoritative press. Poll the intended chord only
    // after delivery because a user may release a modifier before Qt dispatches it.
    if (!registered_ || down_) return;
    down_ = true;
    emit pressed();
    timer_.start();
}
