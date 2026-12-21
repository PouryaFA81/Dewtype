// SPDX-License-Identifier: GPL-3.0-or-later
#include "LanguageCatalog.h"
#include "FileTranscription.h"
#include "TranscriptGuard.h"
#include "TranscriptExport.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QSaveFile>
#include <algorithm>
#include <cmath>
#include <utility>

namespace {
constexpr qint64 stepMs = 24000;
constexpr qint64 contextMs = 850;
constexpr qint64 samplesPerMs = 16;
constexpr qint64 maxMs = 6 * 60 * 60 * 1000;
constexpr qint64 maxPcmBytes = 2 * samplesPerMs * (stepMs + 2 * contextMs + 10);
constexpr qint64 maxJsonBytes = 1024 * 1024;
constexpr qint64 maxChunkMs = 60000;
const QString formats = "wav,mp3,mov,mp4,m4a,3gp,3g2,mj2,matroska,webm,ogg,flac,aac,avi,mpegts,mpeg,asf";
QString ffTime(qint64 ms)
{
    return QString::number(ms / 1000) + "." + QString::number(ms % 1000).rightJustified(3, '0');
}
}

QHash<int, QByteArray> TranscriptParagraphs::roleNames() const
{
    return {{StartRole, "startMs"}, {ContentRole, "content"}, {StampRole, "stamp"}};
}

int TranscriptParagraphs::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : lines_.size();
}

QVariant TranscriptParagraphs::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= lines_.size()) return {};
    const auto &line = lines_.at(index.row());
    if (role == StartRole) return line.startMs;
    if (role == ContentRole) return line.text;
    if (role == StampRole) return stamp(line.startMs);
    return {};
}

void TranscriptParagraphs::edit(int row, const QString &value)
{
    if (row < 0 || row >= lines_.size() || lines_[row].text == value) return;
    lines_[row].text = value.left(32000);
    emit dataChanged(index(row), index(row), {ContentRole});
}

void TranscriptParagraphs::append(qint64 ms, QString text)
{
    if (text.trimmed().isEmpty()) return;
    const int row = lines_.size();
    beginInsertRows({}, row, row);
    lines_.append({ms, text.trimmed()});
    endInsertRows();
}

void TranscriptParagraphs::reset()
{
    beginResetModel();
    lines_.clear();
    endResetModel();
}

QString TranscriptParagraphs::stamp(qint64 ms)
{
    const qint64 s = std::max<qint64>(0, ms / 1000);
    return QString("%1:%2:%3").arg(s / 3600, 2, 10, QLatin1Char('0')).arg((s / 60) % 60, 2, 10, QLatin1Char('0')).arg(s % 60, 2, 10, QLatin1Char('0'));
}

FileTranscription::FileTranscription(QString models, QString worker, const TranscriptPolicy &policy, QString checkpoint, QObject *parent)
    : QObject(parent), models_(std::move(models)), worker_(std::move(worker)), checkpoint_(std::move(checkpoint)), policy_(policy),
      message_(tr("Drop an audio or video file to transcribe on this device."))
{
    watchdog_.setSingleShot(true);
    checkpointEdits_.setSingleShot(true);
    connect(&checkpointEdits_, &QTimer::timeout, this, &FileTranscription::saveCheckpoint);
    connect(&paragraphs_, &QAbstractItemModel::dataChanged, this, [this] { if (keepDraft_) checkpointEdits_.start(400); });
    restoreCheckpoint();
    connect(&watchdog_, &QTimer::timeout, this, [this] { fail(tr("The file processing step timed out.")); });
    connect(&child_, &QProcess::readyReadStandardOutput, this, &FileTranscription::drain);
    connect(&child_, &QProcess::readyReadStandardError, this, [this] { child_.readAllStandardError(); });
    connect(&child_, &QProcess::finished, this, &FileTranscription::completed);
    connect(&child_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (active() && e == QProcess::FailedToStart) fail(tr("A desktop media tool could not start."));
    });
    connect(&child_, &QProcess::started, this, [this] {
        if (phase_ == Phase::Recognize) {
            const auto n = child_.write(pcm_);
            child_.closeWriteChannel();
            if (n != pcm_.size()) fail(tr("Could not pass decoded audio to the speech engine."));
        }
    });
}


FileTranscription::~FileTranscription()
{
    const bool interrupted = active();
    phase_ = Phase::None;
    watchdog_.stop();
    checkpointEdits_.stop();
    child_.disconnect(this);
    if (child_.state() != QProcess::NotRunning) {
        child_.kill();
        child_.waitForFinished(1000);
    }
    if (interrupted) state_ = "interrupted";
    saveCheckpoint();
}

void FileTranscription::updateStatus(QString state, QString message)
{
    state_ = std::move(state);
    message_ = std::move(message);
    emit updated();
}

void FileTranscription::start(const QUrl &localFile, const QString &language)
{
    if (active() || child_.state() != QProcess::NotRunning) return;
    if (!localFile.isLocalFile()) {
        updateStatus("error", tr("Choose a local audio or video file."));
        return;
    }
    const QFileInfo file(localFile.toLocalFile());
    if (!file.isFile() || !file.isReadable() || !file.size() || file.canonicalFilePath().isEmpty()) {
        updateStatus("error", tr("The selected file is empty or unreadable."));
        return;
    }
    if (!recognitionRoute(language)) {
        updateStatus("error", tr("Choose a supported recognition language."));
        return;
    }
    const QDir models(models_);
    if (!QFileInfo(models.filePath(QString::fromLatin1(desktopPacks[recognitionRoute(language)->packIndex].name))).isFile()
        || !QFileInfo(models.filePath("silero_vad.onnx")).isFile()) {
        updateStatus("error", tr("Download this language pack in the dictation panel first."));
        return;
    }
    ffmpeg_ = QStandardPaths::findExecutable("ffmpeg");
    if (ffmpeg_.isEmpty()) {
        updateStatus("error", tr("Install FFmpeg to transcribe audio or video files."));
        return;
    }
    input_ = file.absoluteFilePath();
    sourceName_ = file.fileName();
    validSourceCanonical_ = file.canonicalFilePath();
    sourceSize_ = file.size();
    sourceMtime_ = file.lastModified().toMSecsSinceEpoch();
    language_ = language;
    created_ = QDateTime::currentDateTime();
    paragraphs_.reset();
    cursorMs_ = audioMs_ = 0;
    decode();
    saveCheckpoint();
}

void FileTranscription::decode()
{
    if (cursorMs_ >= maxMs) {
        fail(tr("This recording exceeded the six-hour processing limit. The transcript so far is available."));
        return;
    }
    if (!sameSource()) {
        fail(tr("The selected source is no longer available."));
        return;
    }
    phase_ = Phase::Decode;
    pcm_.clear();
    output_.clear();
    seekMs_ = std::max<qint64>(0, cursorMs_ - contextMs);
    windowMs_ = cursorMs_ + stepMs + contextMs - seekMs_;
    child_.setProgram(ffmpeg_);
    child_.setArguments({"-hide_banner", "-loglevel", "error", "-nostdin", "-protocol_whitelist", "file,pipe",
                         "-format_whitelist", formats, "-threads", "2", "-ss", ffTime(seekMs_), "-i", input_,
                         "-map", "0:a:0", "-vn", "-sn", "-dn", "-t", ffTime(windowMs_),
                         "-ac", "1", "-ar", "16000", "-f", "s16le", "pipe:1"});
    updateStatus("decoding", tr("Reading audio near %1…").arg(TranscriptParagraphs::stamp(cursorMs_)));
    watchdog_.start(maxChunkMs);
    child_.start();
}

void FileTranscription::recognize()
{
    phase_ = Phase::Recognize;
    output_.clear();
    const QDir models(models_);
    child_.setProgram(worker_);
    child_.setArguments({models.filePath(QString::fromLatin1(desktopPacks[recognitionRoute(language_)->packIndex].name)),
                         models.filePath("silero_vad.onnx"), QString::fromLatin1(recognitionRoute(language_)->modelCode), "-"});
    updateStatus("transcribing", tr("Transcribing near %1…").arg(TranscriptParagraphs::stamp(cursorMs_)));
    watchdog_.start(maxChunkMs);
    child_.start();
}

void FileTranscription::drain()
{
    const auto data = child_.readAllStandardOutput();
    if (!active()) return;
    auto &buffer = phase_ == Phase::Decode ? pcm_ : output_;
    const qsizetype max = phase_ == Phase::Decode ? maxPcmBytes : maxJsonBytes;
    if (data.size() > max - buffer.size()) {
        fail(tr("Processing this file exceeded a safe per-chunk size."));
        return;
    }
    buffer.append(data);
}

void FileTranscription::completed(int code, QProcess::ExitStatus status)
{
    watchdog_.stop();
    if (!active()) return;
    drain();
    if (!active()) return;
    if (status != QProcess::NormalExit || code != 0) {
        fail(phase_ == Phase::Decode
            ? tr("FFmpeg could not read a supported audio track from this file.")
            : tr("The offline speech engine could not process this part of the recording."));
        return;
    }
    if (phase_ == Phase::Decode) {
        if (pcm_.size() % 2) { fail(tr("The decoded audio is incomplete.")); return; }
        const qint64 end = seekMs_ + pcm_.size() / (2 * samplesPerMs);
        if (pcm_.isEmpty() && cursorMs_ == 0) { fail(tr("The file has no readable audio.")); return; }
        if (end <= cursorMs_) { finish(); return; }
        audioMs_ = std::min(maxMs, end);
        recognize();
        return;
    }

    QJsonParseError error{};
    const auto json = QJsonDocument::fromJson(output_, &error);
    if (error.error != QJsonParseError::NoError || !json.isObject() || !json.object()["words"].isArray()) {
        fail(tr("The speech engine returned an invalid transcript."));
        return;
    }
    qint64 first = -1;
    QString text;
    for (const auto &item : json.object()["words"].toArray()) {
        const auto word = item.toObject();
        const double localTime = word["start"].toDouble(-1);
        if (!std::isfinite(localTime) || localTime < 0 || localTime > 30) continue;
        const qint64 ms = seekMs_ + std::llround(1000 * localTime);
        if (ms < cursorMs_ || ms >= cursorMs_ + stepMs) continue;
        if (first < 0) first = ms;
        if (!text.isEmpty() && !word["join"].toBool()) text += ' ';
        text += word["text"].toString();
    }
    if (first >= 0) paragraphs_.append(first, policy_.clean(text, language_));
    if (audioMs_ <= cursorMs_ + stepMs) {
        finish();
    } else {
        cursorMs_ += stepMs;
        saveCheckpoint();
        emit chunkCommitted(cursorMs_);
        QTimer::singleShot(0, this, [this] { if (phase_ == Phase::Recognize) decode(); });
    }
}

void FileTranscription::finish()
{
    phase_ = Phase::None;
    pcm_.clear();
    output_.clear();
    updateStatus("done", paragraphs_.rowCount() ? tr("Transcription finished.") : tr("No speech detected in this file."));
    saveCheckpoint();
}

void FileTranscription::fail(const QString &message)
{
    phase_ = Phase::None;
    watchdog_.stop();
    pcm_.clear();
    output_.clear();
    if (child_.state() != QProcess::NotRunning) child_.kill();
    updateStatus("error", message);
    saveCheckpoint();
}

void FileTranscription::cancel()
{
    if (!active()) return;
    phase_ = Phase::None;
    watchdog_.stop();
    if (child_.state() != QProcess::NotRunning) child_.kill();
    pcm_.clear();
    output_.clear();
    updateStatus("canceled", tr("Canceled. Completed sections remain editable."));
    saveCheckpoint();
}

bool FileTranscription::exportTo(const QUrl &target, const QString &format, bool timestamps)
{
    using TranscriptExport::Format;
    if (active() || !target.isLocalFile() || paragraphs_.entries().isEmpty()) return false;
    const QFileInfo destination(target.toLocalFile());
    // Do not replace the original even when the chosen spelling traverses a symlink.
    if (destination.canonicalFilePath() == validSourceCanonical_
        || destination.absoluteFilePath() == QFileInfo(input_).absoluteFilePath()) {
        updateStatus(state_, tr("Cannot overwrite the original recording."));
        return false;
    }
    const QString suffix = destination.suffix().toLower();
    if (suffix != format || (format != "txt" && format != "md" && format != "docx")) {
        updateStatus(state_, tr("Choose a file name ending in .%1.").arg(format));
        return false;
    }
    const auto output = TranscriptExport::render(
        format == "docx" ? Format::Word : format == "md" ? Format::Markdown : Format::Text,
        QFileInfo(sourceName_).completeBaseName(), sourceName_, created_, paragraphs_.entries(), timestamps);
    QSaveFile file(destination.absoluteFilePath());
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly) || file.write(output) != output.size() || !file.commit()) {
        updateStatus(state_, tr("Could not write the transcript."));
        return false;
    }
    updateStatus(state_, tr("Transcript saved."));
    return true;
}

bool FileTranscription::sameSource() const
{
    const QFileInfo file(input_);
    return file.isFile() && file.isReadable()
        && file.canonicalFilePath() == validSourceCanonical_
        && file.size() == sourceSize_ && file.lastModified().toMSecsSinceEpoch() == sourceMtime_;
}

void FileTranscription::setKeepDraft(bool value)
{
    if (keepDraft_ == value || checkpoint_.isEmpty()) return;
    if (!value && QFileInfo::exists(checkpoint_) && !QFile::remove(checkpoint_)) {
        updateStatus(state_, tr("Could not remove the saved draft."));
        return;
    }
    keepDraft_ = value;
    if (value) saveCheckpoint();
    emit updated();
}

void FileTranscription::resume()
{
    if (!resumable() || child_.state() != QProcess::NotRunning) return;
    if (!sameSource()) { fail(tr("The original file changed or moved. Open it again to restart.")); return; }
    ffmpeg_ = QStandardPaths::findExecutable("ffmpeg");
    if (ffmpeg_.isEmpty()) { fail(tr("Install FFmpeg to resume this recording.")); return; }
    decode();
}

void FileTranscription::clearDraft()
{
    if (active()) return;
    if (!checkpoint_.isEmpty() && QFileInfo::exists(checkpoint_) && !QFile::remove(checkpoint_)) {
        updateStatus(state_, tr("Could not remove the saved draft."));
        return;
    }
    checkpointEdits_.stop();
    input_.clear();
    validSourceCanonical_.clear();
    sourceName_.clear();
    cursorMs_ = audioMs_ = 0;
    paragraphs_.reset();
    updateStatus("idle", tr("Drop an audio or video file to transcribe on this device."));
}

void FileTranscription::saveCheckpoint()
{
    if (!keepDraft_ || checkpoint_.isEmpty() || input_.isEmpty()) return;
    QJsonArray items;
    for (const auto &item : paragraphs_.entries())
        items.append(QJsonObject{{"startMs", item.startMs}, {"text", item.text}});
    const auto info = QFileInfo(checkpoint_);
    if (!QDir().mkpath(info.absolutePath())) return;
    QSaveFile file(checkpoint_);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly) || !file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)) return;
    const auto data = QJsonDocument(QJsonObject{
        {"schemaVersion", 1}, {"sourceUri", QUrl::fromLocalFile(input_).toString(QUrl::FullyEncoded)},
        {"sourceCanonical", validSourceCanonical_}, {"sourceBytes", sourceSize_}, {"sourceModifiedMs", sourceMtime_},
        {"sourceName", sourceName_}, {"createdAt", created_.toMSecsSinceEpoch()}, {"language", language_},
        {"cursorMs", cursorMs_}, {"durationMs", audioMs_}, {"status", state_}, {"paragraphs", items},
    }).toJson(QJsonDocument::Compact);
    if (data.size() > 8 * 1024 * 1024 || file.write(data) != data.size()) return;
    file.commit();
}

void FileTranscription::restoreCheckpoint()
{
    if (checkpoint_.isEmpty() || !QFileInfo::exists(checkpoint_)) return;
    QFile file(checkpoint_);
    if (!file.open(QIODevice::ReadOnly) || file.size() > 8 * 1024 * 1024) return;
    QJsonParseError error{};
    const auto doc = QJsonDocument::fromJson(file.read(8 * 1024 * 1024 + 1), &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject()) return;
    const auto object = doc.object();
    const auto source = QUrl(object["sourceUri"].toString());
    const auto language = object["language"].toString();
    const auto cursor = object["cursorMs"].toInteger(-1);
    const auto duration = object["durationMs"].toInteger(-1);
    const auto entries = object["paragraphs"].toArray();
    const QString canonical = object["sourceCanonical"].toString();
    if (object["schemaVersion"].toInt() != 1 || !source.isLocalFile() || canonical.isEmpty()
        || !recognitionRoute(language) || cursor < 0 || cursor > maxMs || cursor % stepMs
        || duration < 0 || duration > maxMs || !object["paragraphs"].isArray() || entries.size() > maxMs / stepMs + 1
        || object["sourceBytes"].toInteger(0) <= 0) return;
    QVector<TranscriptParagraphs::Paragraph> decoded;
    qint64 last = -1;
    for (const auto &item : entries) {
        const auto paragraph = item.toObject();
        const qint64 start = paragraph["startMs"].toInteger(-1);
        const QString text = paragraph["text"].toString();
        if (start <= last || start > duration || text.size() > 32000) return;
        decoded.append({start, text});
        last = start;
    }
    input_ = source.toLocalFile();
    validSourceCanonical_ = canonical;
    sourceSize_ = object["sourceBytes"].toInteger();
    sourceMtime_ = object["sourceModifiedMs"].toInteger();
    sourceName_ = object["sourceName"].toString().left(400);
    created_ = QDateTime::fromMSecsSinceEpoch(object["createdAt"].toInteger());
    language_ = language;
    cursorMs_ = cursor;
    audioMs_ = duration;
    keepDraft_ = true;
    for (const auto &item : decoded) paragraphs_.append(item.startMs, item.text);
    const bool done = object["status"].toString() == "done";
    state_ = done ? "done" : "interrupted";
    message_ = done ? tr("Restored the saved transcript.") : tr("Restored the draft. Resume when you’re ready.");
}
