// SPDX-License-Identifier: GPL-3.0-or-later
#include "LanguageCatalog.h"
#include "PackInstaller.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QUrl>
#include <algorithm>
#include <utility>
#include <zlib.h>

namespace {
const PackRecord &languagePack(const QString &language) { return desktopPacks[recognitionRoute(language)->packIndex]; }

QByteArray unpack(const QByteArray &input, int size)
{
    QByteArray result(size + 1, Qt::Uninitialized);
    z_stream stream{};
    stream.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(input.constData()));
    stream.avail_in = uInt(input.size());
    stream.next_out = reinterpret_cast<Bytef *>(result.data());
    stream.avail_out = uInt(result.size());
    if (inflateInit2(&stream, 15 + 16) != Z_OK) return {};
    const auto code = inflate(&stream, Z_FINISH);
    const bool ok = code == Z_STREAM_END && stream.total_out == uLong(size) && stream.avail_in == 0;
    inflateEnd(&stream);
    if (!ok) return {};
    result.resize(size);
    return result;
}
}

PackInstaller::PackInstaller(QString directory, QObject *parent)
    : QObject(parent), directory_(std::move(directory))
{
    deadline_.setSingleShot(true);
    connect(&deadline_, &QTimer::timeout, this, [this] { stop(tr("Download timed out. Try again.")); });
}

void PackInstaller::setLanguage(const QString &language)
{
    if (running_ || (language != "auto" && !recognitionRoute(language)) || language_ == language) return;
    language_ = language;
    problem_.clear();
    emit changed();
}

bool PackInstaller::present(const PackRecord &pack) const
{
    const QFileInfo info(QDir(directory_).filePath(QString::fromLatin1(pack.name)));
    return info.isFile() && info.size() == pack.unpacked;
}

bool PackInstaller::installed() const
{
    return present(desktopPacks[0]) && (language_ == "auto" ?
        present(languagePack("en")) && present(languagePack("fa")) : present(languagePack(language_)));
}

qreal PackInstaller::progress() const
{
    return total_ ? qreal(completed_ + zipped_.size()) / qreal(total_) : 0;
}

void PackInstaller::download()
{
    if (running_ || installed()) return;
    if (!QDir().mkpath(directory_)) {
        stop(tr("Cannot create the model folder."));
        return;
    }
    pending_.clear();
    completed_ = 0;
    total_ = 0;
    QVector<PackRecord> required{desktopPacks[0]};
    if (language_ == "auto") required << languagePack("en") << languagePack("fa");
    else required.append(languagePack(language_));
    for (const auto &record : required) {
        if (!present(record)) {
            pending_.push_back(record);
            total_ += record.zipped;
        }
    }
    running_ = true;
    problem_.clear();
    next();
}

void PackInstaller::next()
{
    if (pending_.empty()) { stop(); return; }
    zipped_.clear();
    const QString url = QString::fromLatin1(upstream) + QString::fromLatin1(pending_.front().name) + ".gz";
    QNetworkRequest request{QUrl(url)};
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    reply_ = network_.get(request);
    reply_->setReadBufferSize(256 * 1024);
    connect(reply_, &QNetworkReply::readyRead, this, &PackInstaller::drain);
    connect(reply_, &QNetworkReply::finished, this, &PackInstaller::finish);
    deadline_.start(180000);
    emit changed();
}

void PackInstaller::drain()
{
    if (!reply_ || pending_.empty()) return;
    const auto remaining = pending_.front().zipped - zipped_.size();
    zipped_ += reply_->read(remaining + 1);
    if (zipped_.size() > pending_.front().zipped) {
        stop(tr("Download was larger than the verified model size."));
        return;
    }
    emit changed();
}

void PackInstaller::finish()
{
    if (!reply_) return;
    if (reply_->error() != QNetworkReply::NoError || reply_->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200) {
        stop(tr("Could not reach the model download. Try again."));
        return;
    }
    drain();
    if (!reply_ || pending_.empty()) return;
    deadline_.stop();
    reply_->deleteLater();
    reply_ = nullptr;
    const auto pack = pending_.front();
    const auto digest = QCryptographicHash::hash(zipped_, QCryptographicHash::Sha256).toHex();
    if (zipped_.size() != pack.zipped || digest != pack.sha256) {
        stop(tr("Model download did not match its pinned checksum."));
        return;
    }
    const auto raw = unpack(zipped_, pack.unpacked);
    if (raw.isEmpty()) {
        stop(tr("Could not unpack the language model."));
        return;
    }
    QSaveFile file(QDir(directory_).filePath(QString::fromLatin1(pack.name)));
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly) || file.write(raw) != raw.size() || !file.commit()) {
        stop(tr("Could not save the language model."));
        return;
    }
    completed_ += pack.zipped;
    pending_.erase(pending_.begin());
    next();
}

void PackInstaller::cancel()
{
    if (running_) stop(tr("Download canceled."));
}

void PackInstaller::stop(QString problem)
{
    deadline_.stop();
    if (reply_) {
        auto *reply = reply_.data();
        reply_ = nullptr;
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
    running_ = false;
    problem_ = std::move(problem);
    pending_.clear();
    zipped_.clear();
    completed_ = total_ = 0;
    emit changed();
}
