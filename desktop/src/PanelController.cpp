// SPDX-License-Identifier: GPL-3.0-or-later
#include "LanguageCatalog.h"
#include "PanelController.h"
#include "TranscriptGuard.h"
#include "OwnServer.h"
#include <QAudioDevice>
#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMediaDevices>
#include <QStandardPaths>
#include <QtEndian>
#include <algorithm>
#include <cmath>
#include <utility>

namespace {
constexpr int rate = 16000;
constexpr int maxRecordingSeconds = 60;
constexpr qsizetype maxBytes = rate * maxRecordingSeconds * 2;
}

PanelController::PanelController(QString modelDir, QString worker, const TranscriptPolicy &policy, OwnServer &server, QString fixture, QByteArray qaDevice, QObject *parent)
    : QObject(parent), modelDir_(std::move(modelDir)), worker_(std::move(worker)), fixture_(std::move(fixture)), policy_(policy), server_(server),
      message_(fixture_.isEmpty() ? tr("Hold to speak") : tr("Test audio · microphone off")), qaDevice_(std::move(qaDevice))
{
    limit_.setSingleShot(true);
    processingLimit_.setSingleShot(true);
    clipboardLimit_.setSingleShot(true);
    pasteLimit_.setSingleShot(true);
    connect(&pasteLimit_, &QTimer::timeout, &paste_, &QProcess::kill);
    connect(&clipboardLimit_, &QTimer::timeout, &clipboard_, &QProcess::kill);
    connect(&limit_, &QTimer::timeout, this, &PanelController::finish);
    connect(&processingLimit_, &QTimer::timeout, this, [this] {
        if (state_ != "processing") return;
        uploadAudio_.clear();
        setStatus("error", tr("Transcription timed out. Try a shorter recording."));
        process_.kill();
    });
    connect(&process_, &QProcess::started, this, [this] {
        if (state_ != "processing") { process_.kill(); return; }
        const auto expected = audio_.size();
        const auto accepted = process_.write(audio_);
        audio_.clear();
        process_.closeWriteChannel();
        if (accepted != expected) {
            uploadAudio_.clear();
            setStatus("error", tr("The speech engine could not read the recording."));
            process_.kill();
        }
    });
    connect(&process_, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        processingLimit_.stop();
        if (state_ != "processing") return;
        if (status != QProcess::NormalExit || code != 0) {
            uploadAudio_.clear();
            setStatus("error", tr("Recognition failed. Check the language pack and try again."));
            return;
        }
        collectResult();
    });
    connect(&clipboard_, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        clipboardLimit_.stop();
        if (state_ != "ready") { pasteWindow_.clear(); return; }
        if (status == QProcess::NormalExit && code == 0) deliverClipboard();
        else {
            pasteWindow_.clear();
            setStatus("ready", tr("Could not copy. Open in windowed mode to try again."));
        }
    });
    connect(&paste_, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        pasteLimit_.stop();
        if (state_ == "ready")
            setStatus("ready", status == QProcess::NormalExit && code == 0
                ? tr("Paste sent to your app.") : tr("Copied. Paste in your app."));
    });
    connect(&paste_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        pasteLimit_.stop();
        if (state_ == "ready") setStatus("ready", tr("Copied. Paste in your app."));
    });
    connect(&clipboard_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        clipboardLimit_.stop();
        pasteWindow_.clear();
        if (state_ == "ready")
            setStatus("ready", tr("Could not start the Wayland clipboard helper."));
    });
    connect(&process_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        if (state_ == "processing") {
            processingLimit_.stop();
            audio_.clear();
            uploadAudio_.clear();
            setStatus("error", tr("Could not start the offline speech engine."));
        }
    });
    connect(&server_, &OwnServer::result, this, [this](const QString &text) {
        if (state_ != "processing" || pendingLocal_.isEmpty()) return;
        const auto guarded = policy_.clean(text, resultLanguage_).trimmed();
        const auto fallback = std::exchange(pendingLocal_, {});
        if (guarded.isEmpty()) {
            ready(fallback, tr("Server unavailable · using offline transcript"));
            return;
        }
        if (server_.cleanup(guarded)) {
            pendingRemote_ = guarded;
            setStatus("processing", tr("Cleaning up this transcript on your server…"));
        } else {
            ready(expandSnippets(guarded, policy_.snippets()), tr("Ready to copy · own server"));
        }
    });
    connect(&server_, &OwnServer::cleaned, this, [this](const QString &text) {
        if (state_ != "processing" || pendingRemote_.isEmpty()) return;
        const auto fallback = std::exchange(pendingRemote_, {});
        const auto cleaned = policy_.clean(text, resultLanguage_).trimmed();
        ready(expandSnippets(cleaned.isEmpty() ? fallback : cleaned, policy_.snippets()),
              cleaned.isEmpty() ? tr("Cleanup unavailable · using original transcript") : tr("Ready to copy · own server cleanup"));
    });
}

PanelController::~PanelController()
{
    state_ = "idle";
    server_.cancel();
    stopCapture();
    processingLimit_.stop();
    clipboardLimit_.stop();
    pasteLimit_.stop();
    for (auto *child : {&process_, &clipboard_, &paste_}) {
        child->disconnect(this);
        if (child->state() != QProcess::NotRunning) {
            child->kill();
            child->waitForFinished(1000);
        }
    }
}

void PanelController::setStatus(const QString &state, const QString &message)
{
    state_ = state;
    message_ = message;
    emit changed();
}

int PanelController::languageIndex() const
{
    const auto *route = recognitionRoute(language_);
    return route ? int(route - desktopLanguages) : -1;
}

void PanelController::setLanguage(const QString &language)
{
    if (!recognitionRoute(language) || state_ == "listening" || state_ == "processing") return;
    language_ = language;
    emit changed();
}

void PanelController::setAutoDetect(bool enabled)
{
    if (autoDetect_ == enabled || state_ == "listening" || state_ == "processing") return;
    autoDetect_ = enabled;
    emit changed();
}

void PanelController::begin()
{
    if (state_ == "listening" || state_ == "processing" || process_.state() != QProcess::NotRunning) return;
    const QDir models(modelDir_);
    if (!QFileInfo(models.filePath(QString::fromLatin1(desktopPacks[recognitionRoute(autoDetect_ ? "fa" : language_)->packIndex].name))).isFile()
        || !QFileInfo(models.filePath("silero_vad.onnx")).isFile()
        || (autoDetect_ && !QFileInfo(models.filePath(QString::fromLatin1(
            desktopPacks[recognitionRoute("en")->packIndex].name))).isFile())) {
        setStatus("error", tr("This language pack is not installed."));
        return;
    }
#if Q_BYTE_ORDER != Q_LITTLE_ENDIAN
    setStatus("error", tr("This CPU is not supported by this preview."));
    return;
#endif
    pasteWindow_.clear();
    audio_.clear();
    uploadAudio_.clear();
    pendingLocal_.clear();
    pendingRemote_.clear();
    level_ = 0;
    if (!fixture_.isEmpty()) {
        QFile f(fixture_);
        if (!f.open(QIODevice::ReadOnly) || f.size() <= 0 || f.size() > maxBytes || f.size() % 2) {
            setStatus("error", tr("Invalid test audio."));
            return;
        }
        audio_ = f.read(maxBytes);
        setStatus("listening", tr("Test audio · release to transcribe"));
        limit_.start(maxRecordingSeconds * 1000);
        return;
    }

    QAudioFormat format;
    format.setSampleRate(rate);
    format.setChannelCount(1);
    format.setSampleFormat(QAudioFormat::Int16);
    QAudioDevice input;
    if (qaDevice_.isEmpty()) {
        input = QMediaDevices::defaultAudioInput();
    } else {
        for (const auto &device : QMediaDevices::audioInputs())
            if (device.id() == qaDevice_) { input = device; break; }
    }
    if (input.isNull() || !input.isFormatSupported(format)) {
        setStatus("error", tr("No compatible microphone input is available."));
        return;
    }
    source_ = std::make_unique<QAudioSource>(input, format);
    captured_ = source_->start();
    if (!captured_ || source_->error() != QtAudio::NoError) {
        stopCapture();
        setStatus("error", tr("The microphone could not be opened."));
        return;
    }
    connect(captured_, &QIODevice::readyRead, this, &PanelController::drainCapture);
    connect(source_.get(), &QAudioSource::stateChanged, this, [this](QtAudio::State state) {
        if (state_ == "listening" && state == QtAudio::StoppedState && source_ && source_->error() != QtAudio::NoError)
            QTimer::singleShot(0, this, [this] {
                if (state_ != "listening") return;
                setStatus("error", tr("The microphone disconnected."));
                stopCapture();
                audio_.clear();
            });
    });
    setStatus("listening", tr("Listening · release to transcribe"));
    limit_.start(maxRecordingSeconds * 1000);
}

void PanelController::drainCapture()
{
    if (!captured_) return;
    const auto offset = audio_.size();
    audio_.append(captured_->read(maxBytes - offset));
    long double power = 0;
    const auto first = offset - offset % 2;
    const auto count = (audio_.size() - first) / 2;
    for (qsizetype i = 0; i < count; ++i) {
        const auto x = qFromLittleEndian<qint16>(audio_.constData() + first + 2 * i) / 32768.0;
        power += x * x;
    }
    if (count > 0) {
        level_ = std::min(1.0, std::sqrt(double(power / count)) * 4);
        emit changed();
    }
    if (audio_.size() == maxBytes && limit_.remainingTime() > 0)
        limit_.start(0);
}

void PanelController::stopCapture()
{
    limit_.stop();
    captured_ = nullptr;
    if (source_) source_->stop();
    source_.reset();
    level_ = 0;
}

void PanelController::finish()
{
    if (state_ != "listening") return;
    drainCapture();
    stopCapture();
    audio_.truncate(audio_.size() - audio_.size() % 2);
    if (audio_.size() < rate * 2 * 3 / 10) {
        audio_.clear();
        setStatus("idle", tr("No speech detected."));
        return;
    }
    const QDir models(modelDir_);
    if (server_.enabled()) uploadAudio_ = audio_;
    process_.setProgram(worker_);
    QStringList args{models.filePath(QString::fromLatin1(desktopPacks[recognitionRoute(autoDetect_ ? "fa" : language_)->packIndex].name)),
                           models.filePath("silero_vad.onnx"), autoDetect_ ? QStringLiteral("en,fa") : QString::fromLatin1(recognitionRoute(language_)->modelCode), "-"};
    if (autoDetect_) args.append(models.filePath(QString::fromLatin1(desktopPacks[recognitionRoute("en")->packIndex].name)));
    process_.setArguments(args);
    setStatus("processing", tr("Transcribing offline…"));
    processingLimit_.start(90000);
    process_.start();
}

void PanelController::cancel()
{
    if (state_ != "processing" && state_ != "listening") return;
    setStatus("idle", tr("Canceled."));
    stopCapture();
    processingLimit_.stop();
    server_.cancel();
    pendingLocal_.clear();
    pendingRemote_.clear();
    audio_.clear();
    uploadAudio_.clear();
    if (process_.state() != QProcess::NotRunning)
        process_.kill();
}

void PanelController::collectResult()
{
    QJsonParseError error{};
    const auto doc = QJsonDocument::fromJson(process_.readAllStandardOutput(), &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject() || !doc.object()["words"].isArray()) {
        uploadAudio_.clear();
        setStatus("error", tr("The speech engine returned an invalid result."));
        return;
    }
    QString result;
    for (const auto &item : doc.object()["words"].toArray()) {
        const auto word = item.toObject();
        if (!result.isEmpty() && !word["join"].toBool()) result += ' ';
        result += word["text"].toString();
    }
    const auto modelLanguage = doc.object()["language"].toString();
    resultLanguage_ = autoDetect_ && (modelLanguage == "en" || modelLanguage == "fa") ? modelLanguage : language_;
    result = policy_.dictation(result, resultLanguage_).trimmed();
    if (result.isEmpty()) {
        uploadAudio_.clear();
        setStatus("idle", tr("No speech detected."));
        return;
    }
    const bool optedIn = !uploadAudio_.isEmpty() && server_.enabled();
    if (optedIn && server_.transcribe(uploadAudio_, resultLanguage_)) {
        uploadAudio_.clear();
        pendingLocal_ = result;
        setStatus("processing", tr("Sending this dictation to your server…"));
        return;
    }
    uploadAudio_.clear();
    const auto detected = resultLanguage_ == "fa" ? tr("Persian detected") : tr("English detected");
    ready(result, optedIn ? tr("Using offline transcript")
                          : autoDetect_ ? detected : tr("Ready to copy"));
}

void PanelController::ready(QString text, QString message)
{
    transcript_ = std::move(text);
    setStatus("ready", message);
    emit dictated(transcript_);
}

void PanelController::setAutoPaste(bool enabled)
{
    if (autoPaste_ == enabled) return;
    autoPaste_ = enabled;
    if (!enabled) pasteWindow_.clear();
    emit changed();
}

QString PanelController::pasteTarget(bool syntheticOnly)
{
#ifdef Q_OS_LINUX
    if (!QGuiApplication::platformName().startsWith("wayland") ||
        !qEnvironmentVariableIsSet("HYPRLAND_INSTANCE_SIGNATURE")) return {};
    const auto helper = QStandardPaths::findExecutable("hyprctl");
    if (helper.isEmpty()) return {};
    QProcess query;
    query.start(helper, {"-j", "activewindow"});
    if (!query.waitForFinished(180) || query.exitCode() != 0) return {};
    const auto result = QJsonDocument::fromJson(query.readAllStandardOutput()).object();
    // Match only the compositor's opaque window identity. Never use the
    // window title, input text, or clipboard contents for target selection.
    const auto app = result.value("class").toString().toLower();
    if (syntheticOnly && app != "org.dewtype.qapaste") return {};
    static const QStringList excluded{"foot", "alacritty", "kitty", "ghostty", "wezterm", "konsole",
        "gnome-terminal", "org.gnome.terminal", "org.gnome.console", "xterm", "contour", "rio", "org.kde.konsole", "com.mitchellh.ghostty"};
    if (app.isEmpty() || excluded.contains(app)) return {};
    return result.value("address").toString();
#else
    Q_UNUSED(syntheticOnly)
    return {};
#endif
}

void PanelController::deliverClipboard()
{
    const auto originalWindow = std::exchange(pasteWindow_, {});
    const bool synthetic = syntheticPaste_;
    const auto helper = QStandardPaths::findExecutable("wtype");
    if (originalWindow.isEmpty() || !autoPaste_ || helper.isEmpty()) {
        setStatus("ready", tr("Copied. Paste in your app."));
        return;
    }
    // Allow the clipboard provider to attach before sending the single paste
    // chord. If focus moved, leave the transcript on the clipboard instead.
    QTimer::singleShot(70, this, [this, originalWindow, helper, synthetic] {
        if (state_ != "ready") return;
        if (!autoPaste_ || pasteTarget(synthetic) != originalWindow || paste_.state() != QProcess::NotRunning) {
            setStatus("ready", tr("Copied. Paste in your app."));
            return;
        }
        paste_.start(helper, {"-M", "ctrl", "-k", "v", "-m", "ctrl"});
        pasteLimit_.start(1500);
    });
}

void PanelController::copyForShortcut(const QString &target, bool syntheticOnly)
{
    pasteWindow_ = autoPaste_ ? target : QString();
    syntheticPaste_ = syntheticOnly;
    copyText();
}

void PanelController::copy()
{
    pasteWindow_.clear();
    copyText();
}

void PanelController::copyText()
{
    if (transcript_.isEmpty() || state_ == "listening" || state_ == "processing") return;
#ifdef Q_OS_LINUX
    if (QGuiApplication::platformName().startsWith("wayland")) {
        if (clipboard_.state() != QProcess::NotRunning) { pasteWindow_.clear(); return; }
        const auto helper = QStandardPaths::findExecutable("wl-copy");
        if (!helper.isEmpty()) {
            // User-initiated write only. Do not read or preserve someone else's clipboard.
            clipboard_.start(helper, {"--type", "text/plain;charset=utf-8"});
            clipboard_.write(transcript_.toUtf8());
            clipboard_.closeWriteChannel();
            clipboardLimit_.start(2500);
            return;
        }
        if (!QGuiApplication::focusWindow()) {
            setStatus("ready", tr("Install wl-clipboard or open Dewtype in windowed mode to copy."));
            return;
        }
    }
#endif
    pasteWindow_.clear();
    QGuiApplication::clipboard()->setText(transcript_);
    setStatus("ready", tr("Copied. Paste in your app."));
}
