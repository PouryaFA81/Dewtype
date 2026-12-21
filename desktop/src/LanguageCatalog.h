// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "ModelCatalog.h"
#include <QLocale>
#include <QString>
#include <QVariantList>

inline const LanguageRoute *recognitionRoute(const QString &code)
{
    for (const auto &route : desktopLanguages)
        if (code == QLatin1StringView(route.code)) return &route;
    return nullptr;
}

inline QVariantList recognitionLanguages()
{
    QVariantList result;
    for (const auto &route : desktopLanguages) {
        const auto code = QString::fromLatin1(route.code);
        const QLocale locale(code);
        auto label = QLocale::languageToString(locale.language());
        if (label.isEmpty() || locale.language() == QLocale::C) label = code;
        result.append(QVariantMap{{QStringLiteral("code"), code}, {QStringLiteral("label"), label}});
    }
    return result;
}
