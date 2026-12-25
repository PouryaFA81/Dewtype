// SPDX-License-Identifier: GPL-3.0-or-later
#include "LanguageCatalog.h"
#include "LocalProfiles.h"
#include "DesktopUpdates.h"
#include "OwnServer.h"
#include "DictationHistory.h"
#include <QHostAddress>
#include <QTemporaryDir>
#include "TranscriptGuard.h"
#include "PanelController.h"
#include "theme.h"
#include "PackInstaller.h"
#include "GlobalShortcut.h"
#include "FileTranscription.h"
#include "FilePicker.h"
#include "EdgePlacement.h"
#include <QCommandLineParser>
#include <QAudioDevice>
#include <QMediaDevices>
#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegion>
#include <QPointer>
#include <QScreen>
#include <QMouseEvent>
#include <QQuickItem>
#include <QJsonDocument>
#include <QJsonObject>
#include <QElapsedTimer>
#include <optional>
#ifdef Q_OS_WIN
#include <QCursor>
#include <QClipboard>
#include <QFile>
#endif
#include <QStandardPaths>
#include <QSettings>
#include <QTimer>
#include <cstdio>
#include <cstring>
#ifdef DEWTYPE_LAYER_SHELL
#include <LayerShellQt/Window>
#endif

class EdgeInput final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool hovered READ hovered NOTIFY hoveredChanged)
    Q_PROPERTY(bool leftEdge READ leftEdge NOTIFY leftEdgeChanged)
    Q_PROPERTY(bool dragging READ dragging NOTIFY draggingChanged)
public:
    EdgeInput(bool left, bool persistent, bool explicitSide)
        : left_(left), persistent_(persistent)
    {
        cursorTimer_.setInterval(25);
        connect(&cursorTimer_, &QTimer::timeout, this, &EdgeInput::requestCursor);
        connect(&cursorSocket_, &QLocalSocket::connected, this, [this] {
            cursorSocket_.write("j/cursorpos");
            cursorSocket_.flush();
        });
        connect(&cursorSocket_, &QLocalSocket::readyRead, this, [this] {
            cursorReply_ += cursorSocket_.readAll();
            if (cursorReply_.size() > 4096) { cursorSocket_.abort(); return; }
            const auto json = QJsonDocument::fromJson(cursorReply_);
            const auto y = json.object().value("y");
            const auto x = json.object().value("x");
            if (!json.isObject() || !y.isDouble()) return;
            cursorSocket_.abort();
            if (!dragging_) return;
            if (!originY_) originY_ = y.toDouble();
            else applyDelta(y.toDouble() - *originY_);
            if (x.isDouble() && window_ && window_->screen()) {
                if (!originX_) originX_ = x.toDouble();
                const QRect screen = window_->screen()->geometry();
                // Keep the island attached to an edge. Cross the display and
                // approach the opposite edge to snap there while held.
                if (qAbs(x.toDouble() - *originX_) > 90 &&
                        x.toDouble() >= screen.left() && x.toDouble() <= screen.right()) {
                    if (!left_ && x.toDouble() < screen.left() + 76) setSide(true, false);
                    else if (left_ && x.toDouble() > screen.right() - 76) setSide(false, false);
                }
            }
            if (ending_) completeDrag();
        });
        if (!persistent_) return;
        QSettings settings;
        if (!explicitSide) left_ = EdgePlacement::loadSide(settings, left);
        vertical_ = EdgePlacement::loadVertical(settings);
    }
    bool leftEdge() const { return left_; }
    double verticalPosition() const { return vertical_; }
    bool dragging() const { return dragging_; }
#ifdef DEWTYPE_FIXTURE_MODE
    void setTestCursorSocket(const QString &path) { testCursorSocket_ = path; }
#endif

    bool hovered() const { return hovered_; }
    void attach(QQuickWindow *window)
    {
        window_ = window;
        window_->installEventFilter(this);
        connect(window_.data(), &QWindow::screenChanged, this, [this] { watchScreen(); });
        watchScreen();
        showPanel(window->property("expanded").toBool());
    }
    Q_INVOKABLE void beginDrag()
    {
        if (!window_ || !window_->screen()) return;
        if (dragging_) cancelDrag();
        startVertical_ = vertical_;
        startLeft_ = left_;
        localDelta_ = 0;
        previewMoved_ = false;
        originY_.reset();
        originX_.reset();
        ending_ = false;
        cursorPath_.clear();
        const auto platform = QGuiApplication::platformName();
#ifdef DEWTYPE_FIXTURE_MODE
        if (!testCursorSocket_.isEmpty()) cursorPath_ = testCursorSocket_;
#endif
        if (cursorPath_.isEmpty() && platform.startsWith("wayland")) {
            const QString signature = qEnvironmentVariable("HYPRLAND_INSTANCE_SIGNATURE");
            if (!signature.isEmpty()) {
                const auto path = QDir(qEnvironmentVariable("XDG_RUNTIME_DIR")).filePath(
                    "hypr/" + signature + "/.socket.sock");
                if (QFileInfo::exists(path)) cursorPath_ = path;
            }
        }
        // On Hyprland use global logical cursor coordinates. Layer-shell has
        // no global window position in its protocol, so using the local mouse
        // coordinates after moving the layer causes oscillation.
        mode_ = !cursorPath_.isEmpty() ? DragMode::Hyprland
            : platform == "windows" ? DragMode::Global
            : platform.startsWith("wayland") ? DragMode::DropOnly : DragMode::Local;
#ifdef Q_OS_WIN
        if (mode_ == DragMode::Global) originY_ = QCursor::pos().y();
#endif
        dragging_ = true;
        ++dragGeneration_;
        emit draggingChanged();
        if (mode_ == DragMode::Hyprland) {
            requestCursor();
            cursorTimer_.start();
        }
    }
    Q_INVOKABLE void updateDrag(double localDelta)
    {
        if (!dragging_ || ending_ || !std::isfinite(localDelta)) return;
        localDelta_ = localDelta;
        if (mode_ == DragMode::Local) applyDelta(localDelta_);
#ifdef Q_OS_WIN
        if (mode_ == DragMode::Global && originY_) applyDelta(QCursor::pos().y() - *originY_);
#endif
    }
    Q_INVOKABLE void finishDrag(double localDelta)
    {
        if (!dragging_) return;
        updateDrag(localDelta);
        if (mode_ == DragMode::Hyprland) {
            // Take one final global sample on release, then persist exactly once.
            ending_ = true;
            cursorTimer_.stop();
            cursorSocket_.abort();
            requestCursor();
            const auto generation = dragGeneration_;
            QTimer::singleShot(150, this, [this, generation] {
                if (dragging_ && ending_ && generation == dragGeneration_) completeDrag();
            });
        } else {
            if (mode_ == DragMode::DropOnly) applyDelta(localDelta_);
            completeDrag();
        }
    }
    Q_INVOKABLE void cancelDrag()
    {
        if (!dragging_) return;
        vertical_ = startVertical_;
        setSide(startLeft_, false);
        applyPosition();
        endDrag();
    }
    Q_INVOKABLE void switchEdge()
    {
        if (!window_) return;
        setSide(!left_, true);
    }
    Q_INVOKABLE void showPanel(bool expanded)
    {
        if (!window_) return;
        // Keep the layer's coordinates stable across hover. An unchanging tab
        // position avoids stale local click coordinates after a Wayland resize.
        const int railWidth = window_->property("railWidth").toInt();
        const int railHeight = window_->property("railHeight").toInt();
        window_->setMask(expanded ? QRegion() : QRegion(left_ ? 0 : window_->width() - railWidth,
            (window_->height() - railHeight) / 2, railWidth, railHeight));
    }
signals:
    void hoveredChanged();
    void leftEdgeChanged();
    void draggingChanged();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched != window_) return false;
        // Observe the Wayland surface, not a QML sibling below the controls.
        // Buttons can take item-level hover without the pointer leaving Dewtype.
        switch (event->type()) {
        case QEvent::Enter:
        case QEvent::MouseMove:
            setHovered(true);
            break;
        case QEvent::Leave:
        case QEvent::Hide:
            setHovered(false);
            break;
        default:
            break;
        }
        return false;
    }

private:
    enum class DragMode { Local, Global, Hyprland, DropOnly };

    void setSide(bool left, bool save)
    {
        if (!window_ || left_ == left) return;
        left_ = left;
        if (persistent_ && save) {
            QSettings settings;
            EdgePlacement::saveSide(settings, left_);
        }
        emit leftEdgeChanged();
        showPanel(window_->property("expanded").toBool());
        applyPosition();
    }

    void requestCursor()
    {
        if (!dragging_ || mode_ != DragMode::Hyprland) return;
        if (cursorSocket_.state() != QLocalSocket::UnconnectedState) {
            if (cursorRequestAge_.isValid() && cursorRequestAge_.elapsed() > 100) cursorSocket_.abort();
            else return;
        }
        cursorReply_.clear();
        cursorRequestAge_.restart();
        cursorSocket_.connectToServer(cursorPath_);
    }

    void applyDelta(double delta)
    {
        if (!window_ || !window_->screen() || !std::isfinite(delta)) return;
        const auto next = EdgePlacement::moved(startVertical_, delta,
            usableHeight(), window_->height());
        if (qFuzzyCompare(vertical_ + 1, next + 1)) return;
        vertical_ = next;
        previewMoved_ = true;
        applyPosition();
    }

    void completeDrag()
    {
        // If the Hyprland socket is unavailable, the layer was not moved
        // while dragging; the original stable-surface local delta is safe.
        if (mode_ == DragMode::Hyprland && !previewMoved_) applyDelta(localDelta_);
        if (persistent_) {
            QSettings settings;
            if (!qFuzzyCompare(vertical_ + 1, startVertical_ + 1))
                EdgePlacement::saveVertical(settings, vertical_);
            if (left_ != startLeft_) EdgePlacement::saveSide(settings, left_);
        }
        endDrag();
    }

    void endDrag()
    {
        cursorTimer_.stop();
        cursorSocket_.abort();
        dragging_ = false;
        ending_ = false;
        originY_.reset();
        originX_.reset();
        emit draggingChanged();
    }

    void watchScreen()
    {
        disconnect(geometryConnection_);
        if (window_ && window_->screen()) {
            geometryConnection_ = connect(window_->screen(), &QScreen::availableGeometryChanged,
                this, [this] { applyPosition(); });
        }
        applyPosition();
    }

    int usableHeight() const
    {
        const auto *screen = window_->screen();
        const int height = screen->availableGeometry().height();
        // On Wayland a compositor may report the full output as the available
        // geometry but still position a zero-exclusive-zone surface below its
        // top bar. Keep a small lower safety gap in that case.
        const bool noWorkArea = QGuiApplication::platformName().startsWith("wayland") &&
            screen->availableGeometry() == screen->geometry();
        return qMax(window_->height(), height - (noWorkArea ? 40 : 0));
    }

    void applyPosition()
    {
        if (!window_ || !window_->screen()) return;
        [[maybe_unused]] const int top = EdgePlacement::topMargin(vertical_, usableHeight(), window_->height());
#ifdef DEWTYPE_LAYER_SHELL
        if (QGuiApplication::platformName().startsWith("wayland")) {
            auto *surface = LayerShellQt::Window::get(window_);
            const auto anchors = LayerShellQt::Window::Anchors(LayerShellQt::Window::AnchorTop) |
                (left_ ? LayerShellQt::Window::AnchorLeft : LayerShellQt::Window::AnchorRight);
            if (surface->anchors() != anchors) {
                surface->setAnchors(anchors);
                window_->update();
            }
            const QMargins margins(0, top, 0, 0);
            if (surface->margins() != margins) {
                surface->setMargins(margins);
                // Layer-shell requests are committed with the next surface frame.
                // The static island otherwise may not repaint until release.
                window_->update();
            }
        }
#endif
#ifdef Q_OS_WIN
        if (QGuiApplication::platformName() == "windows") {
            const QRect bounds = window_->screen()->availableGeometry();
            window_->setPosition(left_ ? bounds.left() : bounds.right() + 1 - window_->width(),
                bounds.top() + top);
        }
#endif
    }

    void setHovered(bool hovered)
    {
        if (hovered == hovered_) return;
        hovered_ = hovered;
        emit hoveredChanged();
    }

    QPointer<QQuickWindow> window_;
    bool left_ = false;
    bool persistent_ = false;
    bool hovered_ = false;
    double vertical_ = 0.5;
    double startVertical_ = 0.5, localDelta_ = 0.0;
    bool dragging_ = false, ending_ = false, previewMoved_ = false, startLeft_ = false;
    quint64 dragGeneration_ = 0;
    DragMode mode_ = DragMode::Local;
    std::optional<double> originY_, originX_;
    QTimer cursorTimer_;
    QLocalSocket cursorSocket_;
    QByteArray cursorReply_;
    QElapsedTimer cursorRequestAge_;
    QString cursorPath_;
#ifdef DEWTYPE_FIXTURE_MODE
    QString testCursorSocket_;
#endif
    QMetaObject::Connection geometryConnection_;
};

namespace {
QString actionSocket()
{
#ifdef Q_OS_LINUX
    // Keep each Wayland session's control socket private to that runtime.
    const auto runtime = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (!runtime.isEmpty()) return QDir(runtime).filePath("dewtype-desktop-actions-v1");
#endif
    return QStringLiteral("dewtype-desktop-actions-v1");
}
int sendAction(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const auto action = app.arguments().value(2).toLatin1();
    if (action != "press" && action != "release" && action != "cancel" && action != "toggle" && action != "show" && action != "status" && action != "panel-status") return 2;
    QLocalSocket client;
    client.connectToServer(actionSocket());
    if (!client.waitForConnected(750)) return 1;
    if (client.write(action + '\n') < 0) return 1;
    client.flush();
    if (client.bytesToWrite() && !client.waitForBytesWritten(750)) return 1;
    if (!client.bytesAvailable() && !client.waitForReadyRead(750)) return 1;
    const auto reply = client.readLine();
    if ((action == "status" || action == "panel-status") && !reply.isEmpty()) {
        std::fputs(reply.constData(), stdout);
        return 0;
    }
    return reply == "ok\n" ? 0 : 1;
}
}

int main(int argc, char **argv)
{
    if (argc > 1 && std::strcmp(argv[1], "--command") == 0) return sendAction(argc, argv);

    QGuiApplication app(argc, argv);
    app.setApplicationName("dewtype");
    app.setApplicationDisplayName("Dewtype");
    app.setApplicationVersion(QStringLiteral(DEWTYPE_DESKTOP_VERSION));
    app.setDesktopFileName("dewtype");
    app.setWindowIcon(QIcon(":/dewtype.svg"));
    QQuickStyle::setStyle("Material");

    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOption({"models", "Directory containing verified model packs.", "directory"});
    parser.addOption({"edge", "Panel side: left or right.", "side", "right"});
    parser.addOption({"still", "Disable panel and waveform animations."});
    parser.addOption({"compositor-commands", "Allow same-user compositor bindings to control recording."});
    parser.addOption({"solid", "Disable the translucent panel surface."});
    parser.addOption({"windowed", "Open as a normal window instead of an edge panel."});
#ifdef DEWTYPE_FIXTURE_MODE
    parser.addOption({"qa-live-paste", "QA only: paste synthetic audio only into a dedicated Dewtype QA field."});
    parser.addOption({"qa-workspace-shot", "QA only: capture the compact workspace, dictation and normal view.", "directory"});
    parser.addOption({"qa-edge-shot", "QA only: render the edge strip alone to PNG.", "png"});
    parser.addOption({"qa-edge-drag", "QA only: exercise the grip with synthetic pointer events and verify the edge state."});
    parser.addOption({"qa-edge-cursor-feed", "QA only: use an isolated mock Hyprland cursor feed for live drag tests."});
    parser.addOption({"qa-auto", "QA only: auto-detect English/Persian."});
    parser.addOption({"fixture", "QA only: use a local raw PCM fixture instead of the microphone.", "file"});
    parser.addOption({"verify-copy", "QA only: copy synthetic transcription to an isolated compositor clipboard."});
    parser.addOption({"verify-portal", "QA only: use an isolated mock shortcut portal for the fixture test."});
    parser.addOption({"qa-list-audio", "QA only: list explicitly created Dewtype virtual inputs."});
    parser.addOption({"qa-mic", "QA only: capture on a named Dewtype virtual input; no default fallback.", "device"});
    parser.addOption({"qa-mic-wav", "QA only: WAV to feed to the virtual sink.", "wav"});
    parser.addOption({"qa-mic-sink", "QA only: virtual sink name.", "sink"});
    parser.addOption({"qa-media", "QA only: open an explicit synthetic audio or video file.", "file"});
    parser.addOption({"qa-media-output", "QA only: new temporary directory for export and the workspace screenshot.", "directory"});
    parser.addOption({"qa-media-interrupt", "QA only: checkpoint after the first completed part and exit."});
    parser.addOption({"qa-media-resume", "QA only: restore the previous checkpoint and continue."});
    parser.addOption({"qa-media-language", "QA only: media recognition language.", "language", "en"});
    parser.addOption({"qa-media-no-audio", "QA only: expect the selected media to contain no audio."});
    parser.addOption({"qa-media-multi", "QA only: require at least two time-ordered transcript sections."});
    parser.addOption({"qa-media-profile", "QA only: use a local language profile and capture its settings.", "name"});
    parser.addOption({"qa-expected-word", "QA only: expected word in the media fixture.", "word"});
    parser.addOption({"qa-download-language", "QA only: verify this pinned download instead of English and Persian.", "language"});
    parser.addOption({"verify-download", "QA only: fetch and verify models to an explicit temporary directory."});
    parser.addOption({"qa-server-url", "QA only: send a synthetic fixture to a loopback mock.", "url"});
    parser.addOption({"qa-server-cleanup", "QA only: request transcript cleanup from the synthetic loopback mock."});
    parser.addOption({"qa-server-expect", "QA only: expect own-server success instead of offline fallback.", "word"});
    parser.addOption({"qa-history-panel", "QA only: save the synthetic dictation in an isolated directory and capture the history dialog.", "png"});
    parser.addOption({"qa-snippet-panel", "QA only: expand a synthetic phrase and capture the settings dialog.", "png"});
#ifdef Q_OS_WIN
    parser.addOption({"qa-win-hotkey-copy", "QA only: wait for an OS-dispatched Windows chord, then copy the synthetic result."});
#endif
    parser.addOption({"verify-fixture", "QA only: check the panel-to-engine workflow and save a window-only screenshot.", "png"});
#endif
    parser.process(app);
    const auto side = parser.value("edge");
    if (side != "left" && side != "right") return 2;
    const auto models = parser.isSet("models") ? QDir(parser.value("models")).absolutePath()
        : QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)).filePath("models");
#ifdef Q_OS_WIN
    const QString worker = QDir(app.applicationDirPath()).filePath("dewtype-recognize.exe");
#else
    const QString worker = QDir(app.applicationDirPath()).filePath("dewtype-recognize");
#endif
    QString fixture;
    QByteArray qaDevice;
    bool portalTest = false;
    bool syntheticPaste = false;
    QString edgeShot;
    bool windowsHotkeyTest = false;
    bool downloadTest = false;
    [[maybe_unused]] bool copyTest = false;
    QString mediaTest, mediaOut;
    [[maybe_unused]] bool interruptTest = false, resumeTest = false;
#ifdef DEWTYPE_FIXTURE_MODE
    fixture = parser.value("fixture");
    syntheticPaste = parser.isSet("qa-live-paste");
    edgeShot = parser.value("qa-edge-shot");
    if (parser.isSet("qa-edge-drag") && edgeShot.isEmpty()) return 2;
    if (parser.isSet("qa-edge-cursor-feed") && (!parser.isSet("qa-edge-drag") || (app.platformName() != "offscreen" && !app.platformName().startsWith("wayland")))) return 2;
    if ((syntheticPaste || !edgeShot.isEmpty()) && fixture.isEmpty()) return 2;
#ifdef Q_OS_WIN
    windowsHotkeyTest = parser.isSet("qa-win-hotkey-copy");
    if (windowsHotkeyTest && (fixture.isEmpty() || !parser.isSet("verify-fixture") ||
        qEnvironmentVariable("DEWTYPE_QA_VM_ONLY") != "1")) return 2;
#endif
    if (parser.isSet("qa-list-audio")) {
        for (const auto &device : QMediaDevices::audioInputs())
            if (device.id().startsWith("dewtype_qa_")) std::puts(device.id().constData());
        return 0;
    }
    qaDevice = parser.value("qa-mic").toUtf8();
    if (!qaDevice.isEmpty()
        && (!qaDevice.startsWith("dewtype_qa_") || !parser.value("qa-mic-sink").startsWith("dewtype_qa_")
            || parser.value("qa-mic-wav").isEmpty() || !fixture.isEmpty()
            || !parser.isSet("verify-fixture") || parser.isSet("verify-portal"))) return 2;
    portalTest = parser.isSet("verify-portal");
    downloadTest = parser.isSet("verify-download");
    mediaTest = parser.value("qa-media");
    mediaOut = parser.value("qa-media-output");
    interruptTest = parser.isSet("qa-media-interrupt");
    resumeTest = parser.isSet("qa-media-resume");
    if ((interruptTest && resumeTest) || ((interruptTest || resumeTest) && mediaTest.isEmpty())) return 2;
    if (!mediaTest.isEmpty() && (mediaOut.isEmpty() || !QDir(mediaOut).exists())) return 2;
    copyTest = parser.isSet("verify-copy");
    if (copyTest && (fixture.isEmpty() || !parser.isSet("verify-fixture")
                    || qEnvironmentVariable("DEWTYPE_QA_ISOLATED_CLIPBOARD") != qEnvironmentVariable("XDG_RUNTIME_DIR")
                    || !qEnvironmentVariable("XDG_RUNTIME_DIR").startsWith("/tmp/dewtype-sway."))) return 2;
    if (portalTest && (!qEnvironmentVariableIsSet("DEWTYPE_QA_PRIVATE_BUS") || fixture.isEmpty()
                      || !parser.isSet("verify-fixture"))) return 2;
    if (downloadTest && !parser.isSet("models")) return 2;
    if (parser.isSet("qa-snippet-panel") && (fixture.isEmpty() || !parser.isSet("verify-fixture") || copyTest || portalTest)) return 2;
    const auto downloadLanguage = parser.value("qa-download-language");
    if (!downloadLanguage.isEmpty() && (!downloadTest || !recognitionRoute(downloadLanguage))) return 2;
#endif
    const bool settingsActive = mediaTest.isEmpty() && fixture.isEmpty() && qaDevice.isEmpty() && !downloadTest;
    if (settingsActive && !qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT")) {
        QLocalSocket running;
        running.connectToServer(actionSocket());
        if (running.waitForConnected(250)) {
            running.write("show\n");
            running.flush();
            if (running.bytesToWrite() && !running.waitForBytesWritten(750)) return 1;
            if (!running.bytesAvailable() && !running.waitForReadyRead(750)) return 1;
            return running.readLine() == "ok\n" ? 0 : 1;
        }
    }
    TranscriptPolicy policy(settingsActive);
    OwnServer ownServer;
    LocalProfiles localProfiles(settingsActive);
    PanelController backend(models, worker, policy, ownServer, fixture, qaDevice);
    backend.setLanguage(localProfiles.selection());
    if (settingsActive) {
        backend.setAutoPaste(QSettings().value("autoPasteShortcut", true).toBool());
        const QDir dir(models);
        const bool bilingual = QFileInfo(dir.filePath("en-fa.tzf")).isFile() &&
            QFileInfo(dir.filePath("en-ru-uk.tzf")).isFile();
        backend.setAutoDetect(QSettings().value("autoDetectDictation", bilingual && !parser.isSet("windowed")).toBool());
    }
#ifdef DEWTYPE_FIXTURE_MODE
    if (parser.isSet("qa-auto") && !fixture.isEmpty()) backend.setAutoDetect(true);
#endif
    QObject::connect(&backend, &PanelController::changed, &localProfiles, [&] { localProfiles.setLanguage(backend.language()); });
    QObject::connect(&localProfiles, &LocalProfiles::selected, &backend, [&] { backend.setLanguage(localProfiles.selection()); });
    Theme theme;
    PackInstaller packs(models);
    packs.setLanguage(backend.language());
    if (backend.autoDetect()) packs.setLanguage("auto");
    const auto path = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    QString historyPath = settingsActive ? QDir(path).filePath("dictation-history.json") : QString();
    bool qaHistory = false;
#ifdef DEWTYPE_FIXTURE_MODE
    std::unique_ptr<QTemporaryDir> qaHistoryDir;
    if (parser.isSet("qa-history-panel")) {
        if (fixture.isEmpty() || !parser.isSet("verify-fixture") || copyTest || portalTest ||
            parser.isSet("qa-snippet-panel") || parser.isSet("qa-server-url")) return 2;
        qaHistoryDir = std::make_unique<QTemporaryDir>();
        if (!qaHistoryDir->isValid()) return 2;
        historyPath = qaHistoryDir->filePath("synthetic-history.json");
        qaHistory = true;
    }
#endif
    DictationHistory history(historyPath, qaHistory, settingsActive);
    QObject::connect(&backend, &PanelController::dictated, &history, &DictationHistory::add);
    const QString draft = interruptTest || resumeTest ? QDir(mediaOut).filePath("qa-draft.json")
        : mediaTest.isEmpty() && fixture.isEmpty() && qaDevice.isEmpty() && !downloadTest
            ? QDir(path).filePath("transcript-draft.json") : QString();
    FileTranscription files(models, worker, policy, draft);
    FilePicker picker;
    const bool compositorCommands = parser.isSet("compositor-commands");
    GlobalShortcut shortcut(compositorCommands || (!portalTest && !windowsHotkeyTest && (!fixture.isEmpty() || downloadTest)));
    QObject::connect(&shortcut, &GlobalShortcut::pressed, &backend, &PanelController::begin);
    QObject::connect(&shortcut, &GlobalShortcut::released, &backend, &PanelController::finish);
    QObject::connect(&shortcut, &GlobalShortcut::interrupted, &backend, &PanelController::cancel);
    bool savedAutoDetect = backend.autoDetect();
    bool savedAutoPaste = backend.autoPaste();
    QObject::connect(&backend, &PanelController::changed, &packs, [&] {
        packs.setLanguage(backend.autoDetect() ? QStringLiteral("auto") : backend.language());
        if (settingsActive && savedAutoDetect != backend.autoDetect()) {
            savedAutoDetect = backend.autoDetect();
            QSettings().setValue("autoDetectDictation", savedAutoDetect);
        }
        if (settingsActive && savedAutoPaste != backend.autoPaste()) {
            savedAutoPaste = backend.autoPaste();
            QSettings().setValue("autoPasteShortcut", savedAutoPaste);
        }
    });

    qmlRegisterUncreatableType<TranscriptParagraphs>("Dewtype", 1, 0, "TranscriptParagraphs",
                                                   "Transcript paragraphs are owned by the workspace");
    const bool visualPreview = qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT");
    EdgeInput edgeInput(side == "left", settingsActive && !visualPreview, parser.isSet("edge"));
#ifdef DEWTYPE_FIXTURE_MODE
    QTemporaryDir qaCursorDir;
    QLocalServer qaCursorServer;
    double qaCursorY = 500, qaCursorX = 1500;
    int qaCursorRequests = 0;
    if (parser.isSet("qa-edge-cursor-feed")) {
        const auto path = qaCursorDir.filePath("cursor.sock");
        if (!qaCursorDir.isValid() || !qaCursorServer.listen(path)) return 2;
        edgeInput.setTestCursorSocket(path);
        QObject::connect(&qaCursorServer, &QLocalServer::newConnection, &app, [&] {
            while (auto *client = qaCursorServer.nextPendingConnection()) {
                QObject::connect(client, &QLocalSocket::disconnected, client, &QObject::deleteLater);
                auto answer = [&, client] {
                    if (client->readAll() != "j/cursorpos") { client->disconnectFromServer(); return; }
                    ++qaCursorRequests;
                    const auto reply = QJsonDocument(QJsonObject{{"x", qaCursorX}, {"y", qaCursorY}}).toJson();
                    client->write(reply);
                    client->flush();
                    client->disconnectFromServer();
                };
                QObject::connect(client, &QLocalSocket::readyRead, client, answer);
                if (client->bytesAvailable()) answer();
            }
        });
    }
#endif
    DesktopUpdates desktopUpdates;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.rootContext()->setContextProperty("packs", &packs);
    engine.rootContext()->setContextProperty("languageOptions", recognitionLanguages());
    engine.rootContext()->setContextProperty("textPolicy", &policy);
    engine.rootContext()->setContextProperty("localProfiles", &localProfiles);
    engine.rootContext()->setContextProperty("ownServer", &ownServer);
    engine.rootContext()->setContextProperty("dictationHistory", &history);
    engine.rootContext()->setContextProperty("desktopUpdates", &desktopUpdates);
    engine.rootContext()->setContextProperty("files", &files);
    engine.rootContext()->setContextProperty("picker", &picker);
    engine.rootContext()->setContextProperty("globalShortcut", &shortcut);
    engine.rootContext()->setContextProperty("compositorShortcuts", compositorCommands);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("stillMode", parser.isSet("still"));
    engine.rootContext()->setContextProperty("solidMode", parser.isSet("solid"));
#ifdef Q_OS_WIN
    const bool platformEdge = app.platformName() == "windows";
#elif defined(DEWTYPE_LAYER_SHELL)
    const bool platformEdge = app.platformName().startsWith("wayland");
#else
    const bool platformEdge = false;
#endif
    const bool compactEdge = platformEdge && !visualPreview && !parser.isSet("windowed")
#ifdef DEWTYPE_FIXTURE_MODE
        && !parser.isSet("verify-fixture") && mediaTest.isEmpty()
#endif
        ;
    engine.rootContext()->setContextProperty("compactEdge", compactEdge || !edgeShot.isEmpty());
    engine.rootContext()->setContextProperty("edgeInput", &edgeInput);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty()) return 1;
    const auto window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    if (!window) return 1;

    bool fixtureTest = false;
#ifdef DEWTYPE_FIXTURE_MODE
    fixtureTest = parser.isSet("verify-fixture");
    if (fixtureTest && fixture.isEmpty() && qaDevice.isEmpty()) return 2;
    if (parser.isSet("qa-server-url")) {
        const auto url = parser.value("qa-server-url");
        if (!fixtureTest || fixture.isEmpty() || copyTest || portalTest || parser.isSet("qa-snippet-panel")
            || !QHostAddress(transcriptionEndpoint(url).host()).isLoopback()
            || !ownServer.enable(url, "synthetic-qa", "Dewtype\nLibrary", {}, parser.isSet("qa-server-cleanup") ? QString("synthetic-cleanup") : QString())) return 2;
    }
#endif
#ifdef DEWTYPE_LAYER_SHELL
    if (!visualPreview && !parser.isSet("windowed") && app.platformName().startsWith("wayland")) {
        auto *surface = LayerShellQt::Window::get(window);
        surface->setScope(!edgeShot.isEmpty() ? QStringLiteral("dewtype-edge-qa") : QStringLiteral("dewtype-edge"));
        surface->setLayer(LayerShellQt::Window::LayerTop);
        surface->setAnchors(edgeInput.leftEdge() ? LayerShellQt::Window::AnchorLeft : LayerShellQt::Window::AnchorRight);
        surface->setMargins(compactEdge ? QMargins() : QMargins(16, 0, 16, 0));
        surface->setExclusiveZone(0);
        surface->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityNone);
        surface->setActivateOnShow(false);
        surface->setWantsToBeOnActiveScreen(true);
    }
#endif
    QLocalServer server;
    server.setSocketOptions(QLocalServer::UserAccessOption);
    if ((settingsActive || (compositorCommands && syntheticPaste)) && !visualPreview && !fixtureTest && !downloadTest && !server.listen(actionSocket())) {
        // A crash may leave a Unix socket on disk; remove only after proving the name refuses connections.
        QLocalSocket check;
        check.connectToServer(actionSocket());
        const bool connected = check.waitForConnected(300);
        if (connected || check.error() != QLocalSocket::ConnectionRefusedError
            || !QLocalServer::removeServer(actionSocket()) || !server.listen(actionSocket())) {
            std::fputs("Dewtype action socket is already in use or unavailable.\n", stderr);
            return 1;
        }
    }
    enum class Recording { None, Hold, Toggle };
    Recording recording = Recording::None;
    bool copyOnReady = false;
    QString targetWindow;
    auto startHotkey = [&](Recording mode) {
        if (backend.state() == "processing" || backend.state() == "listening") return;
        const auto target = backend.autoPaste() && (fixture.isEmpty() || syntheticPaste)
                          ? PanelController::pasteTarget(syntheticPaste) : QString();
        backend.begin();
        if (backend.state() == "listening") {
            recording = mode;
            copyOnReady = true;
            targetWindow = target;
        }
    };
    QObject::connect(&backend, &PanelController::dictated, &app, [&] {
        if (copyOnReady && (fixture.isEmpty() || (syntheticPaste && !targetWindow.isEmpty())))
            backend.copyForShortcut(targetWindow, syntheticPaste);
        copyOnReady = false;
        targetWindow.clear();
    });
    QObject::connect(&backend, &PanelController::changed, &app, [&] {
        if (backend.state() != "listening") recording = Recording::None;
        if (backend.state() == "error" || backend.state() == "idle") copyOnReady = false;
    });
    QObject::connect(&server, &QLocalServer::newConnection, &app, [&] {
        while (auto *client = server.nextPendingConnection()) {
            client->setReadBufferSize(24);
            QObject::connect(client, &QLocalSocket::disconnected, client, &QObject::deleteLater);
            QTimer::singleShot(1000, client, [client] { client->disconnectFromServer(); });
            auto read = [&, client] {
                if (!client->canReadLine()) return;
                const auto command = client->readLine(24).trimmed();
                if (!compositorCommands && command != "show" && command != "status" && command != "panel-status") {
                    client->disconnectFromServer();
                    return;
                }
                if (command == "press" && backend.state() != "listening") {
                    startHotkey(Recording::Hold);
                } else if (command == "release" && recording == Recording::Hold) {
                    backend.finish();
                } else if (command == "toggle") {
                    if (recording == Recording::Hold) recording = Recording::Toggle;
                    else if (backend.state() == "listening") backend.finish();
                    else startHotkey(Recording::Toggle);
                } else if (command == "cancel") backend.cancel();
                else if (command == "show") {
                    QMetaObject::invokeMethod(window, "openWorkspace");
                } else if (command == "status" || command == "panel-status") {
                    const auto state = command == "status" ? backend.state().toUtf8()
                        : QByteArray(window->property("pinned").toBool() ? "pinned"
                            : window->property("expanded").toBool() ? "hover" : "collapsed");
                    client->write(state + '\n');
                    client->disconnectFromServer();
                    return;
                } else if (command != "press" && command != "release") {
                    client->disconnectFromServer();
                    return;
                }
                client->write("ok\n");
                client->disconnectFromServer();
            };
            QObject::connect(client, &QLocalSocket::readyRead, client, read);
            read();
        }
    });

#ifdef Q_OS_WIN
    if (!visualPreview && !parser.isSet("windowed")) {
        window->setFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus);
        auto *screen = QGuiApplication::screenAt(QCursor::pos());
        if (!screen) screen = QGuiApplication::primaryScreen();
        if (screen) {
            window->setScreen(screen);
            const QRect bounds = screen->availableGeometry();
            const int inset = compactEdge ? 0 : 16;
            window->setPosition(edgeInput.leftEdge() ? bounds.left() + inset : bounds.right() + 1 - window->width() - inset,
                qMax(bounds.top(), bounds.center().y() - window->height() / 2));
        }
    }
#endif
    if (compactEdge || !edgeShot.isEmpty()) edgeInput.attach(window);
    if (!downloadTest && mediaTest.isEmpty()) {
        if (!compactEdge && settingsActive && !visualPreview) {
            if (auto *workspace = window->findChild<QQuickWindow *>("transcriptWorkspace")) {
                workspace->setProperty("compactMode", false);
                workspace->resize(780, 630);
                QMetaObject::invokeMethod(window, "openWorkspace");
            } else return 2;
        } else {
#ifdef DEWTYPE_FIXTURE_MODE
            if (!parser.isSet("qa-workspace-shot"))
#endif
                window->show();
        }
    }
#ifdef DEWTYPE_FIXTURE_MODE
    if (!mediaTest.isEmpty()) {
        const auto workspace = window->findChild<QQuickWindow *>("transcriptWorkspace");
        if (!workspace) return 2;
        workspace->show();
        const auto language = parser.value("qa-media-language");
        const auto profile = parser.value("qa-media-profile");
        if (profile.isEmpty()) backend.setLanguage(language);
        else {
            if (!localProfiles.save(profile, language)) return 9;
            localProfiles.use(0);
            if (backend.language() != language || packs.language() != language) return 9;
        }
        bool verified = false;
        if (interruptTest) {
            files.setKeepDraft(true);
            QObject::connect(&files, &FileTranscription::chunkCommitted, &app, [&](qint64 ms) {
                if (ms == 24000) QCoreApplication::exit(QFileInfo::exists(draft) ? 0 : 8);
            });
        }
        if (resumeTest && !files.resumable()) return 8;
        QObject::connect(&files, &FileTranscription::updated, &app, [&] {
            if (verified || files.active()) return;
            if (files.state() == "error") {
                if (parser.isSet("qa-media-no-audio") && files.paragraphs()->rowCount() == 0
                    && files.message().contains("audio track")) {
                    QCoreApplication::exit(0);
                } else {
                    std::fprintf(stderr, "%s\n", qPrintable(files.message()));
                    QCoreApplication::exit(1);
                }
                return;
            }
            if (files.state() != "done") return;
            verified = true;
            if (parser.isSet("qa-media-no-audio")) { QCoreApplication::exit(3); return; }
            const auto entries = files.paragraphs()->entries();
            if (entries.isEmpty() || (parser.isSet("qa-media-multi") && entries.size() < 2 && !resumeTest)) {
                QCoreApplication::exit(3); return;
            }
            const auto lead = entries.first().text.toLower();
            const auto expected = parser.isSet("qa-expected-word") ? parser.value("qa-expected-word")
                : (language == "fa" ? QString::fromUtf8("سلام") : QStringLiteral("library"));
            if (expected.isEmpty() || !lead.contains(expected, Qt::CaseInsensitive)) {
                std::fprintf(stderr, "Expected synthetic words do not match (%s)\n", qPrintable(lead));
                QCoreApplication::exit(3);
                return;
            }
            for (qsizetype i = 1; i < entries.size(); ++i)
                if (entries[i - 1].startMs >= entries[i].startMs) { QCoreApplication::exit(4); return; }
            files.paragraphs()->edit(0, entries.first().text + QString::fromUtf8("\nQA <&> فارسی"));
            for (const QString ext : {"txt", "md", "docx"}) {
                const auto dest = QUrl::fromLocalFile(QDir(mediaOut).filePath("transcript." + ext));
                if (!files.exportTo(dest, ext, true)) { QCoreApplication::exit(5); return; }
            }
            std::printf("%d timed paragraph(s); %lld ms of decoded source.\n", files.paragraphs()->rowCount(),
                        static_cast<long long>(files.audioMs()));
            QTimer::singleShot(220, &app, [&, workspace, mediaOut, profile] {
                if (!workspace->grabWindow().save(QDir(mediaOut).filePath("transcript.png"))) {
                    QCoreApplication::exit(6);
                    return;
                }
                if (profile.isEmpty()) { QCoreApplication::exit(0); return; }
                auto *dialog = workspace->findChild<QObject *>("profileSettings");
                if (!dialog || !QMetaObject::invokeMethod(dialog, "open")) { QCoreApplication::exit(9); return; }
                QTimer::singleShot(240, &app, [workspace, mediaOut] {
                    QCoreApplication::exit(workspace->grabWindow().save(QDir(mediaOut).filePath("profiles.png")) ? 0 : 9);
                });
            });
        });
        QTimer::singleShot(160, &app, [&] {
            if (resumeTest) files.resume();
            else files.start(QUrl::fromLocalFile(mediaTest), backend.language());
        });
        QTimer::singleShot(90000, &app, [] { QCoreApplication::exit(7); });
        return app.exec();
    }
    if (downloadTest) {
        QStringList queue = downloadLanguage.isEmpty() ? QStringList{"en", "fa"} : QStringList{downloadLanguage};
        bool checking = false;
        auto checkNext = [&] {
            if (checking || packs.running()) return;
            if (!packs.problem().isEmpty()) {
                std::fprintf(stderr, "%s\n", qPrintable(packs.problem()));
                QCoreApplication::exit(1);
                return;
            }
            checking = true;
            while (!queue.isEmpty()) {
                packs.setLanguage(queue.takeFirst());
                if (!packs.installed()) {
                    packs.download();
                    checking = false;
                    if (!packs.running()) QCoreApplication::exit(1);
                    return;
                }
            }
            checking = false;
            QCoreApplication::exit(0);
        };
        QObject::connect(&packs, &PackInstaller::changed, &app, checkNext);
        QTimer::singleShot(0, &app, checkNext);
        QTimer::singleShot(150000, &app, [] { QCoreApplication::exit(5); });
        return app.exec();
    }
    QProcess player;
    bool startedCopy = false;
    if (fixtureTest) {
        const auto shot = parser.value("verify-fixture");
        const auto snippetShot = parser.value("qa-snippet-panel");
        if (!snippetShot.isEmpty() && !policy.saveSnippet("library", "library [synthetic expansion]")) return 2;
        QObject::connect(&backend, &PanelController::changed, &app, [&, shot] {
            if (backend.state() == "error") {
                std::fprintf(stderr, "%s\n", qPrintable(backend.message()));
                QCoreApplication::exit(1);
            } else if (backend.state() == "ready") {
                if (parser.isSet("qa-server-url")) {
                    const auto expected = parser.value("qa-server-expect");
                    const auto success = expected.isEmpty()
                        ? backend.message().contains("using offline transcript") && backend.transcript().contains("library", Qt::CaseInsensitive)
                        : (backend.message().contains("own server") || backend.message().contains("using original transcript")) &&
                           backend.transcript().contains(expected, Qt::CaseInsensitive);
                    QTimer::singleShot(180, &app, [window, shot, success] {
                        QCoreApplication::exit(success && window->grabWindow().save(shot) ? 0 : 9);
                    });
                    return;
                }
                if (qaHistory) {
                    const auto historyShot = parser.value("qa-history-panel");
                    QTimer::singleShot(0, &app, [&, historyShot, shot] {
                        auto *workspace = window->findChild<QQuickWindow *>("transcriptWorkspace");
                        auto *dialog = workspace ? workspace->findChild<QObject *>("historyDialog") : nullptr;
                        if (!dialog || history.entries().size() != 1 || !QFileInfo::exists(historyPath)) {
                            QCoreApplication::exit(9);
                            return;
                        }
                        workspace->show();
                        if (!QMetaObject::invokeMethod(dialog, "open")) { QCoreApplication::exit(9); return; }
                        QTimer::singleShot(260, &app, [&, workspace, shot, historyShot] {
                            if (!window->grabWindow().save(shot) || !workspace->grabWindow().save(historyShot)) {
                                QCoreApplication::exit(9);
                                return;
                            }
                            history.clear();
                            QCoreApplication::exit(QFileInfo::exists(historyPath) ? 9 : 0);
                        });
                    });
                    return;
                }
                if (!snippetShot.isEmpty()) {
                    auto *workspace = window->findChild<QQuickWindow *>("transcriptWorkspace");
                    auto *dialog = workspace ? workspace->findChild<QObject *>("transcriptSettings") : nullptr;
                    if (!dialog || !backend.transcript().contains("library [synthetic expansion]")) {
                        QCoreApplication::exit(9);
                        return;
                    }
                    workspace->resize(460, 390);
                    workspace->show();
                    if (!QMetaObject::invokeMethod(dialog, "open")) { QCoreApplication::exit(9); return; }
                    QTimer::singleShot(250, &app, [workspace, window, shot, snippetShot] {
                        QCoreApplication::exit(window->grabWindow().save(shot)
                            && workspace->grabWindow().save(snippetShot) ? 0 : 9);
                    });
                    return;
                }
#ifdef Q_OS_WIN
                if (windowsHotkeyTest) {
                    if (!startedCopy) {
                        startedCopy = true;
                        backend.copy();
                        return;
                    }
                    const auto text = backend.transcript();
                    const bool passed = text.contains("library", Qt::CaseInsensitive) &&
                        text.contains("notebook", Qt::CaseInsensitive) &&
                        QGuiApplication::clipboard()->text() == text;
                    QTimer::singleShot(180, &app, [window, shot, passed, text] {
                        const bool visual = window->grabWindow().save(shot);
                        if (passed && QGuiApplication::clipboard()->text() == text)
                            QGuiApplication::clipboard()->clear();
                        QCoreApplication::exit(passed && visual ? 0 : 9);
                    });
                    return;
                }
#endif
                if (copyTest && !startedCopy) {
                    startedCopy = true;
                    backend.copy();
                    return;
                }
                if (copyTest && !backend.message().startsWith("Copied")) {
                    QCoreApplication::exit(7);
                    return;
                }
                QTimer::singleShot(180, &app, [&backend, shot, window, copyTest, &parser] {
                    const QString words = backend.transcript().toLower();
                    const auto expected = parser.value("qa-expected-word").toLower();
                    if (expected.isEmpty() ? (!words.contains("library") || !words.contains("morning") ||
                                             !words.contains("notebook")) : !words.contains(expected)) {
                        QCoreApplication::exit(3);
                        return;
                    }
                    if (!window->grabWindow().save(shot)) QCoreApplication::exit(4);
                    else if (!copyTest) QCoreApplication::exit(0);
                    else QTimer::singleShot(1600, qApp, [] { QCoreApplication::exit(0); });
                });
            }
        });
        if (!qaDevice.isEmpty()) {
            QTimer::singleShot(180, &app, [&] {
                backend.begin();
                if (backend.state() != "listening") { QCoreApplication::exit(2); return; }
                player.start("paplay", {"--device=" + parser.value("qa-mic-sink"), parser.value("qa-mic-wav")});
            });
            QObject::connect(&player, &QProcess::finished, &app, [&](int code, QProcess::ExitStatus status) {
                if (code != 0 || status != QProcess::NormalExit) { QCoreApplication::exit(6); return; }
                QTimer::singleShot(300, &app, [&] { backend.finish(); });
            });
            QObject::connect(&player, &QProcess::errorOccurred, &app, [](QProcess::ProcessError) { QCoreApplication::exit(6); });
#ifdef Q_OS_WIN
        } else if (windowsHotkeyTest) {
            auto mark = [shot](const QString &stage) {
                QFile file(shot + stage);
                if (file.open(QIODevice::WriteOnly)) file.write("synthetic QA only\n");
            };
            QObject::connect(&shortcut, &GlobalShortcut::pressed, &app, [mark] { mark(".pressed"); });
            QObject::connect(&shortcut, &GlobalShortcut::released, &app, [mark] { mark(".released"); });
            QTimer::singleShot(180, &app, [&shortcut, shot] {
                shortcut.toggle();
                if (!shortcut.registered()) { QCoreApplication::exit(9); return; }
                QFile marker(shot + ".armed");
                if (!marker.open(QIODevice::WriteOnly) || marker.write("registered\n") < 0)
                    QCoreApplication::exit(9);
            });
#endif
        } else if (portalTest) {
            QTimer::singleShot(180, &app, [&shortcut] { shortcut.toggle(); });
        } else QTimer::singleShot(180, &app, [&backend] {
            backend.begin();
            if (backend.state() != "listening") { QCoreApplication::exit(2); return; }
            backend.cancel();
            if (backend.state() != "idle") { QCoreApplication::exit(2); return; }
            backend.begin();
            if (backend.state() != "listening") { QCoreApplication::exit(2); return; }
            backend.finish();
            if (backend.state() != "processing") QCoreApplication::exit(2);
        });
        QTimer::singleShot(windowsHotkeyTest ? 60000 : 12000, &app, [] { QCoreApplication::exit(5); });
    }
#endif
#ifdef DEWTYPE_FIXTURE_MODE
    if (parser.isSet("qa-workspace-shot")) {
        const QDir out(parser.value("qa-workspace-shot"));
        if (fixture.isEmpty() || !out.exists()) return 2;
        auto *workspace = window->findChild<QQuickWindow *>("transcriptWorkspace");
        if (!workspace) return 2;
        window->hide();
        if (!QMetaObject::invokeMethod(window, "openWorkspace")) return 2;
        QTimer::singleShot(500, &app, [&, workspace, out] {
            if (!workspace->isVisible() || workspace->property("page").toInt() != 0 ||
                !workspace->grabWindow().save(out.filePath("workspace-files.png")) ||
                !QMetaObject::invokeMethod(workspace, "openDictationSettings")) {
                QCoreApplication::exit(3); return;
            }
            QTimer::singleShot(350, &app, [&, workspace, out] {
                if (workspace->property("page").toInt() != 1 ||
                    !workspace->grabWindow().save(out.filePath("workspace-dictation.png")) ||
                    !QMetaObject::invokeMethod(workspace, "toggleWindowMode")) {
                    QCoreApplication::exit(4); return;
                }
                QTimer::singleShot(950, &app, [&, workspace, out] {
                    if (workspace->property("compactMode").toBool() || workspace->property("page").toInt() != 1 ||
                        !workspace->grabWindow().save(out.filePath("workspace-normal.png")) ||
                        !QMetaObject::invokeMethod(workspace, "toggleWindowMode")) {
                        QCoreApplication::exit(5); return;
                    }
                    QTimer::singleShot(700, &app, [workspace] {
                        QCoreApplication::exit(workspace->property("compactMode").toBool() &&
                            workspace->property("page").toInt() == 1 && workspace->isVisible() ? 0 : 6);
                    });
                });
            });
        });
        return app.exec();
    }
#endif
    if (!edgeShot.isEmpty()) {
        window->setProperty("pinned", true);
        QTimer::singleShot(600, &app, [&, window, edgeShot] {
            if (!window->grabWindow().save(edgeShot)) { QCoreApplication::exit(1); return; }
#ifdef DEWTYPE_FIXTURE_MODE
            if (parser.isSet("qa-edge-drag")) {
                auto *grip = window->findChild<QQuickItem *>("islandMoveHandle");
                if (!grip) { QCoreApplication::exit(2); return; }
                for (int i = 0; i < 4; ++i) {
                    const QStringList names{"islandTalk", "islandPin", "islandCopy", "islandSettings"};
                    auto *button = window->findChild<QQuickItem *>(names.at(i));
                    if (!button || qAbs(button->mapToScene(QPointF()).y() - (54 + 42 * i)) > 0.01) {
                        std::fprintf(stderr, "Original icon alignment changed.\n");
                        QCoreApplication::exit(6); return;
                    }
                }
                const auto origin = grip->mapToScene(QPointF(grip->width() / 2, grip->height() / 2));
                const auto destination = origin + QPointF(0, 120);
                auto pointer = [window](QEvent::Type type, QPointF point, Qt::MouseButton button, Qt::MouseButtons buttons) {
                    QMouseEvent event(type, point, window->mapToGlobal(point.toPoint()), button, buttons, Qt::NoModifier);
                    QCoreApplication::sendEvent(window, &event);
                };
                const auto initial = edgeInput.verticalPosition();
                const bool initialSide = edgeInput.leftEdge();
                if (window->screen()) qaCursorX = initialSide ? window->screen()->geometry().left() + 20
                    : window->screen()->geometry().right() - 20;
                window->setProperty("previewing", true);
                window->setProperty("pinned", false);
                pointer(QEvent::MouseButtonPress, origin, Qt::LeftButton, Qt::LeftButton);
                window->setProperty("previewing", false);
                if (!edgeInput.dragging() || !window->property("expanded").toBool()) {
                    QCoreApplication::exit(3); return;
                }
                QTimer::singleShot(500, &app, [&, window, origin, destination, pointer, initial, initialSide, edgeShot] {
                    qaCursorY += 120;
                    pointer(QEvent::MouseMove, destination, Qt::NoButton, Qt::LeftButton);
                    QTimer::singleShot(500, &app, [&, window, origin, destination, pointer, initial, initialSide, edgeShot] {
                        if (!edgeInput.dragging() || !window->property("expanded").toBool() ||
                            edgeInput.verticalPosition() <= initial || backend.state() != "idle") {
                            std::fprintf(stderr, "Island was not expanded and moving before release.\n");
                            QCoreApplication::exit(4); return;
                        }
                        const auto dragShot = QFileInfo(edgeShot).dir().filePath("edge-during-drag.png");
                        if (!window->grabWindow().save(dragShot)) { QCoreApplication::exit(8); return; }
                        std::puts("Drag geometry updated before release."); std::fflush(stdout);
                        if (parser.isSet("qa-edge-cursor-feed") && window->screen())
                            qaCursorX = initialSide ? window->screen()->geometry().right() - 20
                                                   : window->screen()->geometry().left() + 20;
                        QTimer::singleShot(400, &app, [&, window, origin, destination, pointer, initial, initialSide] {
                            if (parser.isSet("qa-edge-cursor-feed") &&
                                (!edgeInput.dragging() || edgeInput.leftEdge() == initialSide)) {
                                std::fputs("Island did not cross to the opposite edge while held.\n", stderr);
                                QCoreApplication::exit(10); return;
                            }
                            pointer(QEvent::MouseButtonRelease, destination, Qt::LeftButton, Qt::NoButton);
                            QTimer::singleShot(200, &app, [&, window, origin, pointer, initial, initialSide] {
                                if (edgeInput.dragging() || window->property("moving").toBool() ||
                                    edgeInput.verticalPosition() <= initial || backend.state() != "idle") {
                                    QCoreApplication::exit(4); return;
                                }
                                window->setProperty("pinned", true);
                                pointer(QEvent::MouseButtonPress, origin, Qt::RightButton, Qt::RightButton);
                                pointer(QEvent::MouseButtonRelease, origin, Qt::RightButton, Qt::NoButton);
                                const bool crossed = parser.isSet("qa-edge-cursor-feed");
                                if (edgeInput.leftEdge() != (crossed ? initialSide : !initialSide) || backend.state() != "idle") {
                                    QCoreApplication::exit(5); return;
                                }
                                const int requests = qaCursorRequests;
                                QTimer::singleShot(120, &app, [&, initial, requests] {
                                    if (parser.isSet("qa-edge-cursor-feed") &&
                                        (requests < 2 || qaCursorRequests != requests)) {
                                        QCoreApplication::exit(7); return;
                                    }
                                    std::printf("Centered icon positions, expanded live drag, side switch and stopped cursor feed passed: %f -> %f.\n",
                                        initial, edgeInput.verticalPosition());
                                    QCoreApplication::exit(0);
                                });
                            });
                        });
                    });
                });
                return;
            }
#endif
            QCoreApplication::exit(0);
        });
    }
    if (visualPreview) {
        const auto shot = qEnvironmentVariable("OMARCHY_LOOK_SCREENSHOT");
        QTimer::singleShot(900, &app, [window, shot, &backend] {
            const auto match = window->findChild<QObject *>("panelLanguage");
            const auto label = backend.autoDetect() ? QVariant(QCoreApplication::translate("Main", "Auto-detect"))
                : recognitionLanguages().value(backend.languageIndex()).toMap().value("label");
            const bool displayed = match && !label.toString().isEmpty() && match->property("displayText") == label;
            QCoreApplication::exit(displayed && window->grabWindow().save(shot) ? 0 : 1);
        });
    }
    return app.exec();
}

#include "main.moc"
