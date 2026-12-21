// SPDX-License-Identifier: GPL-3.0-or-later
#include "DesktopUpdates.h"
#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QTimer>
#include <QVersionNumber>

namespace {
constexpr qsizetype maxBytes = 1024;
const QUrl manifest(QStringLiteral("https://pouryafa81.github.io/Dewtype/desktop-version.json"));
}

DesktopUpdates::DesktopUpdates(QObject *parent) : QObject(parent) {}

QString DesktopUpdates::parseVersion(const QByteArray &json)
{
    if (json.size() > maxBytes) return {};
    const auto object = QJsonDocument::fromJson(json).object();
    const auto version = object["version"].toString();
    static const QRegularExpression valid(QStringLiteral(
        R"(\A(0|[1-9][0-9]{0,3})\.(0|[1-9][0-9]{0,3})\.(0|[1-9][0-9]{0,3})\z)"));
    if (!valid.match(version).hasMatch() || object["tag"].toString() != "desktop-v" + version) return {};
    return version;
}

void DesktopUpdates::check()
{
    if (m_checking) return;
    m_checking = true;
    m_message = tr("Checking for a desktop release…");
    m_releasePage.clear();
    emit changed();

    QNetworkRequest request(manifest);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(8000);
    auto *reply = m_network.get(request);
    reply->setReadBufferSize(maxBytes + 1);
    QTimer::singleShot(8000, reply, [reply] { if (!reply->isFinished()) reply->abort(); });
    connect(reply, &QIODevice::readyRead, reply, [reply] {
        if (reply->bytesAvailable() > maxBytes) reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const auto version = reply->error() == QNetworkReply::NoError && status == 200
            ? parseVersion(reply->read(maxBytes + 1)) : QString();
        reply->deleteLater();
        const auto installed = QCoreApplication::applicationVersion();
        if (version.isEmpty()) {
            m_message = tr("Couldn’t check for updates. Try again later.");
        } else if (QVersionNumber::fromString(version) > QVersionNumber::fromString(installed)) {
            m_message = tr("Desktop %1 is available. You’re on %2.").arg(version, installed);
            m_releasePage = QUrl("https://github.com/PouryaFA81/Dewtype/releases/tag/desktop-v" + version);
        } else {
            m_message = tr("You’re up to date on Desktop %1.").arg(installed);
        }
        m_checking = false;
        emit changed();
    });
}
