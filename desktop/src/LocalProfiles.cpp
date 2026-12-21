// SPDX-License-Identifier: GPL-3.0-or-later
#include "LocalProfiles.h"
#include "LanguageCatalog.h"
#include <QSettings>

namespace {
constexpr qsizetype maxProfiles = 24;
bool valid(const QString &name, const QString &language)
{
    return !name.isEmpty() && name.size() <= 60 && name.simplified() == name && recognitionRoute(language);
}
}

LocalProfiles::LocalProfiles(bool persist) : persist_(persist)
{
    if (!persist_) return;
    QSettings settings;
    setLanguage(settings.value("defaultLanguage", "en").toString());
    for (const auto &value : settings.value("localProfiles").toList()) {
        const auto record = value.toMap();
        const auto name = record.value("name").toString();
        const auto language = record.value("language").toString();
        if (valid(name, language)) entries_.append(record);
        if (entries_.size() == maxProfiles) break;
    }
}

bool LocalProfiles::save(const QString &name, const QString &language, int replace)
{
    const auto label = name.simplified();
    if (!valid(label, language) || replace < -1 || replace >= entries_.size()) return false;
    for (qsizetype i = 0; i < entries_.size(); ++i)
        if (i != replace && !entries_[i].toMap().value("name").toString().compare(label, Qt::CaseInsensitive))
            return false;
    const QVariantMap map{{"name", label}, {"language", language}};
    if (replace >= 0) entries_[replace] = map;
    else if (entries_.size() < maxProfiles) entries_.append(map);
    else return false;
    store();
    return true;
}

void LocalProfiles::remove(int index)
{
    if (index < 0 || index >= entries_.size()) return;
    entries_.removeAt(index);
    store();
}

void LocalProfiles::use(int index)
{
    if (index >= 0 && index < entries_.size())
        setLanguage(entries_[index].toMap().value("language").toString());
}

void LocalProfiles::setLanguage(const QString &language)
{
    if (selection_ == language || !recognitionRoute(language)) return;
    selection_ = language;
    if (persist_) QSettings().setValue("defaultLanguage", language);
    emit selected();
}

void LocalProfiles::store()
{
    if (persist_) {
        QSettings settings;
        if (entries_.isEmpty()) settings.remove("localProfiles");
        else settings.setValue("localProfiles", entries_);
    }
    emit changed();
}
