// SPDX-License-Identifier: GPL-3.0-or-later
#include "GlobalShortcut.h"
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QGuiApplication>
#include <QUuid>
#include <utility>

struct ShortcutEntry { QString id; QVariantMap options; };
using ShortcutList = QList<ShortcutEntry>;
Q_DECLARE_METATYPE(ShortcutEntry)
Q_DECLARE_METATYPE(ShortcutList)

QDBusArgument &operator<<(QDBusArgument &a, const ShortcutEntry &s)
{
    a.beginStructure(); a << s.id << s.options; a.endStructure();
    return a;
}

const QDBusArgument &operator>>(const QDBusArgument &a, ShortcutEntry &s)
{
    a.beginStructure(); a >> s.id >> s.options; a.endStructure();
    return a;
}

namespace {
const QString service = QStringLiteral("org.freedesktop.portal.Desktop");
const QString desktop = QStringLiteral("/org/freedesktop/portal/desktop");
const QString shortcuts = QStringLiteral("org.freedesktop.portal.GlobalShortcuts");
const QString request = QStringLiteral("org.freedesktop.portal.Request");
const QString sessionIf = QStringLiteral("org.freedesktop.portal.Session");
const QString action = QStringLiteral("dewtype-push-to-talk");

QString token()
{
    return "dewtype_" + QUuid::createUuid().toString(QUuid::Id128);
}

QString busSender()
{
    QString sender = QDBusConnection::sessionBus().baseService();
    if (sender.startsWith(":")) sender.remove(0, 1);
    return sender.replace('.', '_');
}

void closePortal(const QString &path, const QString &interface)
{
    if (!path.isEmpty())
        QDBusConnection::sessionBus().send(QDBusMessage::createMethodCall(service, path, interface, "Close"));
}
}

GlobalShortcut::GlobalShortcut(bool disabled, QObject *parent)
    : QObject(parent), disabled_(disabled)
{
    qDBusRegisterMetaType<ShortcutEntry>();
    qDBusRegisterMetaType<ShortcutList>();
    timer_.setSingleShot(true);
    connect(&timer_, &QTimer::timeout, this, [this] {
        stop(tr("Shortcut setup timed out. Use the panel controls or try again."));
    });
    auto bus = QDBusConnection::sessionBus();
    if (available()) {
        bus.connect(service, desktop, shortcuts, "Activated", this, SLOT(activated(QDBusObjectPath,QString,qulonglong,QVariantMap)));
        bus.connect(service, desktop, shortcuts, "Deactivated", this, SLOT(deactivated(QDBusObjectPath,QString,qulonglong,QVariantMap)));
    }
}

GlobalShortcut::~GlobalShortcut()
{
    clearRequest(true);
    closePortal(session_, sessionIf);
}

bool GlobalShortcut::available() const
{
#ifdef Q_OS_LINUX
    return !disabled_ && QGuiApplication::platformName().startsWith("wayland")
        && QDBusConnection::sessionBus().isConnected();
#else
    return false;
#endif
}

void GlobalShortcut::toggle()
{
    if (!available()) return;
    if (registered_ || pending()) { stop(tr("Global shortcut off.")); return; }
    start(false);
}

void GlobalShortcut::start(bool bind)
{
    const QString nonce = token();
    binding_ = bind;
    request_ = desktop + "/request/" + busSender() + "/" + nonce;
    QVariantMap options{{"handle_token", nonce}};
    if (!bind) options.insert("session_handle_token", token());
    auto bus = QDBusConnection::sessionBus();
    if (!bus.connect(service, request_, request, "Response", this, SLOT(response(uint,QVariantMap,QDBusMessage)))) {
        stop(tr("The shortcut portal is unavailable."));
        return;
    }
    auto message = QDBusMessage::createMethodCall(service, desktop, shortcuts, bind ? "BindShortcuts" : "CreateSession");
    if (bind) {
        ShortcutList entries{{action, {{"description", tr("Hold to dictate with Dewtype")}, {"preferred_trigger", "CTRL+SHIFT+F9"}}}};
        message << QVariant::fromValue(QDBusObjectPath(session_)) << QVariant::fromValue(entries) << QString() << options;
    } else {
        message << options;
    }
    status_ = tr("Waiting for the desktop shortcut portal…");
    emit changed();
    timer_.start(30000);
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(message, 8000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, expected = request_](QDBusPendingCallWatcher *done) {
        const QDBusPendingReply<QDBusObjectPath> result = *done;
        done->deleteLater();
        if (request_ != expected) return; // Response or cancellation already handled.
        if (result.isError() || result.value().path() != expected)
            stop(tr("The desktop could not register the shortcut. The panel controls still work."));
    });
}

void GlobalShortcut::clearRequest(bool close)
{
    timer_.stop();
    if (request_.isEmpty()) return;
    const auto path = std::exchange(request_, QString());
    QDBusConnection::sessionBus().disconnect(service, path, request, "Response", this, SLOT(response(uint,QVariantMap,QDBusMessage)));
    if (close) closePortal(path, request);
}

void GlobalShortcut::response(uint code, const QVariantMap &result, const QDBusMessage &message)
{
    if (message.path() != request_) return;
    clearRequest(false);
    if (code != 0) {
        stop(tr("Shortcut was not set. The panel controls still work."));
        return;
    }
    if (!binding_) {
        const auto path = result.value("session_handle").toString();
        if (!path.startsWith(desktop + "/session/" + busSender() + "/")) {
            stop(tr("The desktop did not return a shortcut session."));
            return;
        }
        session_ = path;
        QDBusConnection::sessionBus().connect(service, session_, sessionIf, "Closed", this, SLOT(sessionClosed()));
        start(true);
        return;
    }
    const auto value = result.value("shortcuts");
    const auto entries = value.canConvert<ShortcutList>() ? value.value<ShortcutList>() : qdbus_cast<ShortcutList>(value);
    for (const auto &entry : entries) {
        if (entry.id != action) continue;
        registered_ = true;
        const auto trigger = entry.options.value("trigger_description").toString();
        status_ = trigger.isEmpty() ? tr("Shortcut registered. Assign it in desktop settings.") : tr("Hold %1 to dictate.").arg(trigger);
        emit changed();
        return;
    }
    stop(tr("The desktop did not grant a shortcut."));
}

void GlobalShortcut::stop(const QString &status)
{
    clearRequest(true);
    if (!session_.isEmpty()) {
        QDBusConnection::sessionBus().disconnect(service, session_, sessionIf, "Closed", this, SLOT(sessionClosed()));
        closePortal(std::exchange(session_, QString()), sessionIf);
    }
    if (down_) { down_ = false; emit interrupted(); }
    registered_ = false;
    status_ = status;
    emit changed();
}

void GlobalShortcut::activated(const QDBusObjectPath &session, const QString &id, qulonglong, const QVariantMap &)
{
    if (!registered_ || down_ || session.path() != session_ || id != action) return;
    down_ = true;
    emit pressed();
}

void GlobalShortcut::deactivated(const QDBusObjectPath &session, const QString &id, qulonglong, const QVariantMap &)
{
    if (!registered_ || !down_ || session.path() != session_ || id != action) return;
    down_ = false;
    emit released();
}

void GlobalShortcut::sessionClosed()
{
    stop(tr("The desktop closed the shortcut. The panel controls still work."));
}
