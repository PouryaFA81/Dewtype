// SPDX-License-Identifier: GPL-3.0-or-later
#include "OwnServer.h"
#include <QDataStream>
#include <QHostAddress>
#include <QHttpMultiPart>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QSet>

namespace {
constexpr qsizetype maxAudio = 32000 * 60;
constexpr qsizetype maxResponse = 256 * 1024;
constexpr auto path = "/v1/audio/transcriptions";

bool allowPlain(const QString &host)
{
    // Only literal private/loopback addresses or exact localhost. Unlike Android's
    // optional HTTP presets, DNS names must use verified TLS on desktop.
    if (host.compare("localhost", Qt::CaseInsensitive) == 0) return true;
    const QHostAddress ip(host);
    if (ip.isLoopback()) return true;
    if (ip.protocol() != QAbstractSocket::IPv4Protocol) return false;
    return ip.isInSubnet(QHostAddress("10.0.0.0"), 8)
        || ip.isInSubnet(QHostAddress("172.16.0.0"), 12)
        || ip.isInSubnet(QHostAddress("192.168.0.0"), 16)
        || ip.isInSubnet(QHostAddress("100.64.0.0"), 10);
}

void field(QHttpMultiPart *body, const QByteArray &name, const QByteArray &value)
{
    QHttpPart part;
    part.setHeader(QNetworkRequest::ContentDispositionHeader, "form-data; name=\"" + name + "\"");
    part.setBody(value);
    body->append(part);
}
}

QUrl transcriptionEndpoint(const QString &base)
{
    if (base.size() > 1024) return {};
    const QUrl url(base.trimmed(), QUrl::StrictMode);
    if (!url.isValid() || url.host().isEmpty() || url.authority().contains('@') ||
        url.hasQuery() || url.hasFragment() || url.port(80) <= 0) return {};
    if (url.scheme() != "https" && (url.scheme() != "http" || !allowPlain(url.host()))) return {};
    auto encodedPath = url.path(QUrl::FullyEncoded);
    while (encodedPath.endsWith('/')) encodedPath.chop(1);
    if (!encodedPath.endsWith(path)) encodedPath += path;
    QUrl result = url;
    result.setPath(encodedPath, QUrl::StrictMode);
    return result;
}

QString dictionaryPrompt(const QString &terms)
{
    static const QRegularExpression separator(QStringLiteral(R"([\r\n]+)"));
    QStringList unique;
    QSet<QString> seen;
    for (const auto &raw : terms.left(4096).split(separator, Qt::SkipEmptyParts)) {
        const auto term = raw.trimmed();
        if (term.isEmpty() || term.size() > 120 || seen.contains(term)) continue;
        seen.insert(term);
        unique.append(term);
        if (unique.size() == 48) break;
    }
    return unique.join(", ");
}

QByteArray pcm16Wav(const QByteArray &pcm)
{
    if (pcm.size() < 9600 || pcm.size() > maxAudio || pcm.size() % 2) return {};
    QByteArray result;
    QDataStream out(&result, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);
    out.writeRawData("RIFF", 4);
    out << quint32(36 + pcm.size());
    out.writeRawData("WAVEfmt ", 8);
    out << quint32(16) << quint16(1) << quint16(1) << quint32(16000) << quint32(32000) << quint16(2) << quint16(16);
    out.writeRawData("data", 4);
    out << quint32(pcm.size());
    out.writeRawData(pcm.constData(), pcm.size());
    return result;
}

OwnServer::OwnServer(QObject *parent) : QObject(parent)
{
    network_.setProxy(QNetworkProxy::NoProxy);
    deadline_.setSingleShot(true);
    connect(&deadline_, &QTimer::timeout, this, [this] {
        dropReply();
        emit result({});
    });
}

OwnServer::~OwnServer() { dropReply(); }

bool OwnServer::enable(const QString &address, const QString &model, const QString &terms, const QString &token)
{
    if (reply_) return false;
    const auto endpoint = transcriptionEndpoint(address);
    static const QRegularExpression headerSafe(QStringLiteral(R"(\A[!-~]*\z)"));
    const auto key = token.trimmed();
    if (endpoint.isEmpty() || model.trimmed().isEmpty() || model.size() > 128 || terms.size() > 4096 ||
        key.size() > 2048 || !headerSafe.match(key).hasMatch() ||
        (!key.isEmpty() && endpoint.scheme() != "https" && !QHostAddress(endpoint.host()).isLoopback()
            && endpoint.host() != "localhost")) {
        problem_ = tr("Enter a valid HTTPS or private server URL and a model. Tokens require HTTPS or loopback.");
        emit changed();
        return false;
    }
    endpoint_ = endpoint;
    model_ = model.trimmed();
    terms_ = terms;
    token_ = key.toLatin1();
    problem_.clear();
    network_.clearAccessCache();
    emit changed();
    return true;
}

void OwnServer::disable()
{
    dropReply();
    endpoint_.clear();
    model_.clear();
    terms_.clear();
    token_.clear();
    problem_.clear();
    network_.clearAccessCache();
    emit changed();
}

bool OwnServer::transcribe(const QByteArray &pcm, const QString &language)
{
    if (!enabled() || reply_) return false;
    const auto wav = pcm16Wav(pcm);
    if (wav.isEmpty()) return false;
    auto *form = new QHttpMultiPart(QHttpMultiPart::FormDataType);
    QHttpPart file;
    file.setHeader(QNetworkRequest::ContentDispositionHeader, "form-data; name=\"file\"; filename=\"dictation.wav\"");
    file.setHeader(QNetworkRequest::ContentTypeHeader, "audio/wav");
    file.setBody(wav);
    form->append(file);
    field(form, "model", model_.toUtf8());
    field(form, "language", language.toLatin1());
    field(form, "response_format", "json");
    const auto prompt = dictionaryPrompt(terms_);
    if (!prompt.isEmpty()) field(form, "prompt", prompt.toUtf8());
    QNetworkRequest request(endpoint_);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    request.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
    request.setRawHeader("Accept", "application/json");
    if (!token_.isEmpty()) request.setRawHeader("Authorization", "Bearer " + token_);
    bytes_.clear();
    auto *started = network_.post(request, form);
    reply_ = started;
    form->setParent(started);
    started->setReadBufferSize(32 * 1024);
    connect(started, &QNetworkReply::readyRead, this, &OwnServer::collect);
    connect(started, &QNetworkReply::finished, this, [this, started] {
        if (reply_ != started) return;
        collect();
        if (reply_ != started) return;
        QString text;
        if (started->error() == QNetworkReply::NoError
            && started->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200) {
            const auto value = QJsonDocument::fromJson(bytes_).object().value("text").toString().trimmed();
            if (value.size() <= 32000) text = value;
        }
        dropReply();
        emit result(text);
    });
    deadline_.start(20000);
    return true;
}

void OwnServer::collect()
{
    if (!reply_) return;
    bytes_ += reply_->read(maxResponse - bytes_.size() + 1);
    if (bytes_.size() > maxResponse) {
        dropReply();
        emit result({});
    }
}

void OwnServer::dropReply()
{
    deadline_.stop();
    if (reply_) {
        auto *active = reply_.data();
        reply_ = nullptr;
        active->disconnect(this);
        if (!active->isFinished()) active->abort();
        active->deleteLater();
    }
    bytes_.clear();
}

void OwnServer::cancel() { dropReply(); }
