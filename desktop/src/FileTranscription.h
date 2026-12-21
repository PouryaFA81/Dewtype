// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QAbstractListModel>
#include <QByteArray>
#include <QDateTime>
#include <QProcess>
#include <QString>
#include <QTimer>
#include <QUrl>
#include <QVector>

class TranscriptPolicy;

class TranscriptParagraphs final : public QAbstractListModel {
    Q_OBJECT
public:
    struct Paragraph { qint64 startMs; QString text; };
    enum Role { StartRole = Qt::UserRole + 1, ContentRole, StampRole };
    using QAbstractListModel::QAbstractListModel;
    QHash<int, QByteArray> roleNames() const override;
    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    Q_INVOKABLE void edit(int row, const QString &value);
    void append(qint64 startMs, QString text);
    void reset();
    const QVector<Paragraph> &entries() const { return lines_; }
    static QString stamp(qint64 ms);
private:
    QVector<Paragraph> lines_;
};

class FileTranscription final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString state READ state NOTIFY updated)
    Q_PROPERTY(QString message READ message NOTIFY updated)
    Q_PROPERTY(QString sourceName READ sourceName NOTIFY updated)
    Q_PROPERTY(qint64 audioMs READ audioMs NOTIFY updated)
    Q_PROPERTY(bool active READ active NOTIFY updated)
    Q_PROPERTY(bool keepDraft READ keepDraft WRITE setKeepDraft NOTIFY updated)
    Q_PROPERTY(bool resumable READ resumable NOTIFY updated)
    Q_PROPERTY(TranscriptParagraphs *paragraphs READ paragraphs CONSTANT)
public:
    FileTranscription(QString models, QString worker, const TranscriptPolicy &policy, QString checkpoint = {}, QObject *parent = nullptr);
    ~FileTranscription() override;
    QString state() const { return state_; }
    QString message() const { return message_; }
    QString sourceName() const { return sourceName_; }
    qint64 audioMs() const { return audioMs_; }
    bool active() const { return phase_ == Phase::Decode || phase_ == Phase::Recognize; }
    TranscriptParagraphs *paragraphs() { return &paragraphs_; }
    bool keepDraft() const { return keepDraft_; }
    void setKeepDraft(bool value);
    bool resumable() const { return !active() && (state_ == "canceled" || state_ == "error" || state_ == "interrupted") && !input_.isEmpty(); }
    Q_INVOKABLE void start(const QUrl &localFile, const QString &language);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void resume();
    Q_INVOKABLE void clearDraft();
    Q_INVOKABLE bool exportTo(const QUrl &target, const QString &format, bool timestamps);
signals:
    void updated();
    void chunkCommitted(qint64 positionMs);
private:
    enum class Phase { None, Decode, Recognize };
    void decode();
    void recognize();
    void drain();
    void completed(int code, QProcess::ExitStatus status);
    void fail(const QString &message);
    void finish();
    void updateStatus(QString state, QString message);
    void saveCheckpoint();
    void restoreCheckpoint();
    bool sameSource() const;
    QString models_, worker_, input_, sourceName_, language_, ffmpeg_;
    QString validSourceCanonical_, checkpoint_;
    const TranscriptPolicy &policy_;
    qint64 sourceSize_{}, sourceMtime_{};
    bool keepDraft_{};
    QDateTime created_;
    QString state_{"idle"}, message_;
    TranscriptParagraphs paragraphs_;
    QProcess child_;
    QTimer watchdog_, checkpointEdits_;
    QByteArray pcm_, output_;
    qint64 cursorMs_{}, seekMs_{}, windowMs_{}, audioMs_{};
    Phase phase_{Phase::None};
};
