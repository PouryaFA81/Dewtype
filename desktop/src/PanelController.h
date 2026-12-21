// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QAudioSource>
#include <QByteArray>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QString>
#include <QTimer>
#include <memory>

class TranscriptPolicy;
class OwnServer;

class PanelController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    Q_PROPERTY(QString transcript READ transcript NOTIFY changed)
    Q_PROPERTY(QString language READ language WRITE setLanguage NOTIFY changed)
    Q_PROPERTY(int languageIndex READ languageIndex NOTIFY changed)
    Q_PROPERTY(bool autoDetect READ autoDetect WRITE setAutoDetect NOTIFY changed)
    Q_PROPERTY(bool autoPaste READ autoPaste WRITE setAutoPaste NOTIFY changed)
    Q_PROPERTY(qreal level READ level NOTIFY changed)
public:
    PanelController(QString modelDir, QString worker, const TranscriptPolicy &policy, OwnServer &server, QString fixture = {}, QByteArray qaDevice = {}, QObject *parent = nullptr);
    ~PanelController() override;
    QString state() const { return state_; }
    QString message() const { return message_; }
    QString transcript() const { return transcript_; }
    QString language() const { return language_; }
    int languageIndex() const;
    qreal level() const { return level_; }
    bool autoDetect() const { return autoDetect_; }
    void setAutoDetect(bool enabled);
    void setLanguage(const QString &language);
    Q_INVOKABLE void begin();
    Q_INVOKABLE void finish();
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void copy();
    bool autoPaste() const { return autoPaste_; }
    void setAutoPaste(bool enabled);
    static QString pasteTarget(bool syntheticOnly = false);
    void copyForShortcut(const QString &target, bool syntheticOnly);
signals:
    void changed();
    void dictated(const QString &text);
private:
    void copyText();
    void deliverClipboard();
    void drainCapture();
    void stopCapture();
    void setStatus(const QString &state, const QString &message);
    void collectResult();
    void ready(QString text, QString message);
    QString modelDir_, worker_, fixture_;
    const TranscriptPolicy &policy_;
    OwnServer &server_;
    QString state_{"idle"}, message_, transcript_, language_{"en"};
    QByteArray audio_, qaDevice_, uploadAudio_;
    QString pendingLocal_, pendingRemote_, resultLanguage_{"en"};
    bool autoDetect_{false}, autoPaste_{true}, syntheticPaste_{false};
    QString pasteWindow_;
    std::unique_ptr<QAudioSource> source_;
    QPointer<QIODevice> captured_;
    QProcess process_, clipboard_, paste_;
    QTimer limit_, processingLimit_, clipboardLimit_, pasteLimit_;
    qreal level_{};
};
