// SPDX-License-Identifier: GPL-3.0-or-later
#include "DictationHistory.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSettings>

namespace {
constexpr qsizetype maxEntries = 200;
constexpr qint64 maxFileBytes = 20 * 1024 * 1024;
constexpr qsizetype maxText = 32000;
}

DictationHistory::DictationHistory(QString path, bool enabled, bool persistPreference)
    : path_(std::move(path)), enabled_(enabled), persistPreference_(persistPreference)
{
    if (path_.isEmpty()) { enabled_ = false; return; }
    if (persistPreference_) enabled_ = QSettings().value("keepDictationHistory", false).toBool();
    QFile file(path_);
    if (!file.exists()) return;
    if (!file.open(QIODevice::ReadOnly) || file.size() > maxFileBytes) {
        readFailed_ = true;
        problem_ = tr("Local history could not be read. Clear it before saving new entries.");
        return;
    }
    QJsonParseError error{};
    const auto doc = QJsonDocument::fromJson(file.read(maxFileBytes + 1), &error);
    if (error.error != QJsonParseError::NoError || !doc.isArray()) {
        readFailed_ = true;
        problem_ = tr("Local history could not be read. Clear it before saving new entries.");
        return;
    }
    for (const auto &item : doc.array()) {
        const auto row = item.toObject();
        const auto text = row.value("text").toString();
        const auto date = row.value("timeMillis").toInteger(0);
        if (!text.trimmed().isEmpty() && text.size() <= maxText && date > 0)
            entries_.append(QVariantMap{{"timeMillis", date}, {"text", text}});
        if (entries_.size() == maxEntries) break;
    }
}

void DictationHistory::setEnabled(bool enabled)
{
    if (path_.isEmpty() || enabled == enabled_) return;
    enabled_ = enabled;
    if (persistPreference_) QSettings().setValue("keepDictationHistory", enabled);
    emit changed();
}

void DictationHistory::add(const QString &text)
{
    const auto clean = text.trimmed();
    if (!enabled_ || readFailed_ || clean.isEmpty() || clean.size() > maxText) return;
    auto updated = entries_;
    updated.prepend(QVariantMap{{"timeMillis", QDateTime::currentMSecsSinceEpoch()}, {"text", clean}});
    if (updated.size() > maxEntries) updated.removeLast();
    store(updated);
}

void DictationHistory::remove(int index)
{
    if (index < 0 || index >= entries_.size()) return;
    auto updated = entries_;
    updated.removeAt(index);
    store(updated);
}

void DictationHistory::clear() { store({}); }

void DictationHistory::store(const QVariantList &updated)
{
    if (path_.isEmpty()) return;
    bool success = false;
    if (updated.isEmpty()) {
        success = !QFile::exists(path_) || QFile::remove(path_);
    } else if (QDir().mkpath(QFileInfo(path_).absolutePath())) {
        const auto data = QJsonDocument(QJsonArray::fromVariantList(updated)).toJson(QJsonDocument::Compact);
        QSaveFile file(path_);
        file.setDirectWriteFallback(false);
        success = data.size() <= maxFileBytes && file.open(QIODevice::WriteOnly)
            && file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)
            && file.write(data) == data.size() && file.commit();
    }
    if (success) { entries_ = updated; readFailed_ = false; }
    problem_ = success ? QString() : tr("Local history could not be updated.");
    emit changed();
}
