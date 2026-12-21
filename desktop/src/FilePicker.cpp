// SPDX-License-Identifier: GPL-3.0-or-later
#include "FilePicker.h"
#ifndef Q_OS_WIN
#include <QDBusConnection>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#endif
#include <QGuiApplication>
#include <QUuid>
#include <QWindow>
#include <utility>
#ifdef Q_OS_WIN
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>
#include <cwchar>
#include <array>
#endif

#ifndef Q_OS_WIN
namespace {
const QString portal = QStringLiteral("org.freedesktop.portal.Desktop");
const QString desktop = QStringLiteral("/org/freedesktop/portal/desktop");
const QString requestInterface = QStringLiteral("org.freedesktop.portal.Request");
}
#endif

FilePicker::FilePicker(QObject *parent) : QObject(parent)
{
    deadline_.setSingleShot(true);
    connect(&deadline_, &QTimer::timeout, this, [this] { clear(true, tr("The file picker did not respond.")); });
}
FilePicker::~FilePicker() { clear(true); }
void FilePicker::openMedia() { choose({}); }
void FilePicker::saveTranscript(const QString &ext)
{
    if (ext == "txt" || ext == "md" || ext == "docx") choose(ext);
}

void FilePicker::choose(const QString &ext)
{
    if (busy()) return;
    extension_ = ext;
    error_.clear();
    const bool save = !extension_.isEmpty();
#ifdef Q_OS_WIN
    std::array<wchar_t, 32768> file{};
    const std::wstring extNative = ext.toStdWString();
    if (save) {
        const auto suggested = (QStringLiteral("transcript.") + ext).toStdWString();
        std::wmemcpy(file.data(), suggested.data(), suggested.size());
    }
    OPENFILENAMEW choose{};
    choose.lStructSize = sizeof choose;
    if (const auto window = QGuiApplication::focusWindow())
        choose.hwndOwner = reinterpret_cast<HWND>(window->winId());
    choose.lpstrFilter = save ? L"Transcript\0*.*\0\0" : L"Audio and video\0*.wav;*.mp3;*.m4a;*.mp4;*.mkv;*.webm;*.ogg;*.flac;*.aac;*.mov;*.avi\0All files\0*.*\0\0";
    choose.lpstrFile = file.data();
    choose.nMaxFile = DWORD(file.size());
    choose.lpstrDefExt = save ? extNative.c_str() : nullptr;
    choose.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST
        | (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    request_ = QStringLiteral("native");
    emit changed();
    const bool accepted = save ? GetSaveFileNameW(&choose) : GetOpenFileNameW(&choose);
    request_.clear();
    if (accepted) {
        const auto url = QUrl::fromLocalFile(QString::fromWCharArray(file.data()));
        if (save) emit saved(url); else emit opened(url);
    } else if (CommDlgExtendedError() != 0) {
        error_ = tr("Windows could not open the file picker.");
    }
    emit changed();
#else
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        clear(false, tr("No file picker is available here. Drag a local recording into the workspace."));
        return;
    }
    auto sender = bus.baseService();
    if (sender.startsWith(":")) sender.remove(0, 1);
    sender.replace('.', '_');
    const QString token = "dewtype_" + QUuid::createUuid().toString(QUuid::Id128);
    request_ = desktop + "/request/" + sender + "/" + token;
    if (!bus.connect(portal, request_, requestInterface, "Response", this, SLOT(response(uint,QVariantMap,QDBusMessage)))) {
        clear(false, tr("Could not start the system file picker."));
        return;
    }
    QVariantMap options{{"handle_token", token}, {"modal", true}};
    if (save) options.insert("current_name", QStringLiteral("transcript.") + ext);
    else options.insert("multiple", false);
    auto message = QDBusMessage::createMethodCall(portal, desktop,
        "org.freedesktop.portal.FileChooser", save ? "SaveFile" : "OpenFile");
    message << QString() << (save ? tr("Save transcript") : tr("Choose audio or video")) << options;
    const auto expected = request_;
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(message, 10000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, expected](QDBusPendingCallWatcher *w) {
        const QDBusPendingReply<QDBusObjectPath> reply = *w;
        w->deleteLater();
        if (request_ == expected && (reply.isError() || reply.value().path() != expected))
            clear(true, tr("The system file picker could not open."));
    });
    deadline_.start(180000);
    emit changed();
#endif
}

void FilePicker::clear(bool cancel, const QString &error)
{
    deadline_.stop();
    error_ = error;
#ifndef Q_OS_WIN
    if (!request_.isEmpty()) {
        const auto old = std::exchange(request_, QString());
        auto bus = QDBusConnection::sessionBus();
        bus.disconnect(portal, old, requestInterface, "Response", this, SLOT(response(uint,QVariantMap,QDBusMessage)));
        if (cancel) bus.send(QDBusMessage::createMethodCall(portal, old, requestInterface, "Close"));
    }
#else
    Q_UNUSED(cancel);
    request_.clear();
#endif
    emit changed();
}

#ifndef Q_OS_WIN
void FilePicker::response(uint code, const QVariantMap &results, const QDBusMessage &message)
{
    if (message.path() != request_) return;
    const bool save = !extension_.isEmpty();
    clear(false);
    if (code != 0) return;
    const auto urls = results.value("uris").toStringList();
    const auto url = QUrl(urls.value(0));
    if (!url.isLocalFile()) {
        clear(false, tr("The file picker did not provide a local file."));
        return;
    }
    if (save) emit saved(url);
    else emit opened(url);
}
#endif
