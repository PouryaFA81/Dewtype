// SPDX-License-Identifier: GPL-3.0-or-later
#include "OwnServer.h"
#include <QCoreApplication>
#include <QEventLoop>
#include <QHostAddress>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QtEndian>

namespace {
struct Server {
    QTcpServer socket;
    QByteArray wire;
    QByteArray response;
    int count{};
    explicit Server(QByteArray message) : response(std::move(message))
    {
        QObject::connect(&socket, &QTcpServer::newConnection, &socket, [this] {
            auto *peer = socket.nextPendingConnection();
            QObject::connect(peer, &QTcpSocket::readyRead, &socket, [this, peer] {
                wire += peer->readAll();
                const auto head = wire.indexOf("\r\n\r\n");
                if (head < 0) return;
                for (const auto &line : wire.left(head).split('\n')) {
                    if (!line.toLower().startsWith("content-length:")) continue;
                    if (wire.size() < head + 4 + line.sliced(15).trimmed().toLongLong()) return;
                    ++count;
                    peer->write(response);
                    peer->disconnectFromHost();
                    break;
                }
            });
        });
    }
    bool start() { return socket.listen(QHostAddress::LocalHost); }
    QString url() const { return QStringLiteral("http://127.0.0.1:%1").arg(socket.serverPort()); }
};

QByteArray response(const QByteArray &status, const QByteArray &body, const QByteArray &extra = {})
{
    return "HTTP/1.1 " + status + "\r\nConnection: close\r\nContent-Type: application/json\r\nContent-Length: "
        + QByteArray::number(body.size()) + "\r\n" + extra + "\r\n" + body;
}

bool run(OwnServer &client, Server &server, const QByteArray &pcm, const QString &expected)
{
    QEventLoop until;
    QTimer watchdog;
    watchdog.setSingleShot(true);
    QString actual = "(no result)";
    const auto connection = QObject::connect(&client, &OwnServer::result, &until, [&](const auto &text) {
        actual = text;
        until.quit();
    });
    QObject::connect(&watchdog, &QTimer::timeout, &until, &QEventLoop::quit);
    if (!client.enable(server.url(), "synthetic-asr", " Dewtype \n فارسی \n Dewtype ", "fixture-token")
        || !client.transcribe(pcm, "fa")) return false;
    watchdog.start(6500);
    until.exec();
    QObject::disconnect(connection);
    return actual == expected && server.count == 1;
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (transcriptionEndpoint("https://example.invalid/sub%20path/v1/audio/transcriptions/").toEncoded() !=
        "https://example.invalid/sub%20path/v1/audio/transcriptions" ||
        transcriptionEndpoint("http://192.168.1.42:1234").isEmpty() ||
        transcriptionEndpoint("http://[::1]:1234").isEmpty() ||
        !transcriptionEndpoint("http://example.invalid").isEmpty() ||
        !transcriptionEndpoint("https://user@example.invalid").isEmpty() ||
        !transcriptionEndpoint("https://example.invalid/?token=x").isEmpty() ||
        !transcriptionEndpoint("https://example.invalid/#fragment").isEmpty() ||
        dictionaryPrompt(" Dewtype \n فارسی \n Dewtype ") != QString::fromUtf8("Dewtype, فارسی")) return 1;
    const QByteArray pcm(12000, 'f');
    const QByteArray wav = pcm16Wav(pcm);
    if (wav.size() != pcm.size() + 44 || !wav.startsWith("RIFF") || wav.sliced(8, 8) != "WAVEfmt " ||
        qFromLittleEndian<quint32>(wav.constData() + 24) != 16000 ||
        wav.sliced(36, 4) != "data" || wav.sliced(44) != pcm || !pcm16Wav("bad").isEmpty()) return 2;
    OwnServer client;
    if (client.transcribe(pcm, "fa") || client.enable("http://192.168.1.42", "model", "", "token") ||
        client.enable("http://127.0.0.1", "model", "", "token\r\nheader")) return 3;
    Server healthy(response("200 OK", R"({"text":"synthetic Persian transcript"})"));
    if (!healthy.start() || !run(client, healthy, pcm, "synthetic Persian transcript") ||
        !healthy.wire.startsWith("POST /v1/audio/transcriptions HTTP/1.1") ||
        !healthy.wire.toLower().contains("authorization: bearer fixture-token") ||
        !healthy.wire.contains("filename=\"dictation.wav\"") || !healthy.wire.contains(wav) ||
        !healthy.wire.contains("synthetic-asr") || !healthy.wire.contains("\r\n\r\nfa\r\n") ||
        !healthy.wire.contains(QString::fromUtf8("Dewtype, فارسی").toUtf8())) return 3;
    Server forbidden(response("200 OK", "{}"));
    if (!forbidden.start()) return 4;
    Server redirect(response("307 Temporary Redirect", "{}", "Location: " + forbidden.url().toUtf8() + "\r\n"));
    if (!redirect.start() || !run(client, redirect, pcm, {}) || forbidden.count != 0) return 4;
    Server broken(response("503 Unavailable", R"({"text":"not a transcript"})"));
    if (!broken.start() || !run(client, broken, pcm, {})) return 5;
    Server large(response("200 OK", QByteArray(280 * 1024, ' ')));
    if (!large.start() || !run(client, large, pcm, {})) return 6;
    client.disable();
    return client.enabled() || client.transcribe(pcm, "fa") || !client.terms().isEmpty() ? 7 : 0;
}
