// SPDX-License-Identifier: GPL-3.0-or-later
#include "GlobalShortcut.h"
#include <QCoreApplication>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

namespace {
constexpr int hotkeyId = 0x44d;
bool held(int code) { return (GetAsyncKeyState(code) & 0x8000) != 0; }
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
    if (!disabled_) QCoreApplication::instance()->installNativeEventFilter(this);
}

GlobalShortcut::~GlobalShortcut()
{
    if (!disabled_) QCoreApplication::instance()->removeNativeEventFilter(this);
    if (registered_) UnregisterHotKey(nullptr, hotkeyId);
}

bool GlobalShortcut::available() const { return !disabled_; }

void GlobalShortcut::toggle()
{
    if (!available()) return;
    if (registered_) {
        UnregisterHotKey(nullptr, hotkeyId);
        registered_ = false;
        timer_.stop();
        if (down_) { down_ = false; emit interrupted(); }
        status_ = tr("Shortcut off.");
    } else if (RegisterHotKey(nullptr, hotkeyId, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, VK_SPACE)) {
        registered_ = true;
        status_ = tr("Hold Ctrl+Alt+Space to dictate.");
    } else {
        status_ = tr("Ctrl+Alt+Space is unavailable. Use the panel controls.");
    }
    emit changed();
}

bool GlobalShortcut::nativeEventFilter(const QByteArray &type, void *raw, qintptr *)
{
    if (type != "windows_dispatcher_MSG" || !registered_ || !raw) return false;
    const auto *message = static_cast<const MSG *>(raw);
    if (message->message != WM_HOTKEY || message->wParam != WPARAM(hotkeyId)) return false;
    if (!down_ && held(VK_CONTROL) && held(VK_MENU) && held(VK_SPACE)) {
        down_ = true;
        emit pressed();
        timer_.start();
    }
    return true;
}
