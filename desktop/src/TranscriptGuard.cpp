// SPDX-License-Identifier: GPL-3.0-or-later
#include "TranscriptGuard.h"
#include <QRegularExpression>
#include <QSet>
#include <QSettings>
#include <QStringList>

namespace {
QString collapseCharacters(const QString &word)
{
    static const QRegularExpression repeats(QStringLiteral(R"((.{2,8}?)\1{3,})"));
    static const QRegularExpression letters(QStringLiteral(R"((\p{L})\1{4,})"));
    QString result;
    qsizetype position = 0;
    if (word.size() >= 8) {
        while (position < word.size()) {
            const auto match = repeats.match(word, position);
            if (!match.hasMatch()) break;
            const auto unit = match.capturedView(1);
            result += QStringView(word).sliced(position, match.capturedStart() - position);
            result += unit;
            position = match.capturedEnd();
            qsizetype partial = 0;
            while (position + partial < word.size() && partial < unit.size() - 1
                   && word[position + partial] == unit[partial]) ++partial;
            position += partial;
        }
    }
    result += QStringView(word).sliced(position);
    return result.replace(letters, QStringLiteral(R"(\1\1\1)"));
}

QSet<QChar::Script> scriptsFor(const QString &code)
{
    using C = QChar;
    if (code == "ar" || code == "fa") return {C::Script_Arabic};
    if (code == "ur") return {C::Script_Arabic, C::Script_Latin};
    if (code == "ru" || code == "uk") return {C::Script_Cyrillic};
    if (code == "hi" || code == "mr") return {C::Script_Devanagari, C::Script_Latin};
    if (code == "km") return {C::Script_Khmer};
    if (code == "uz") return {C::Script_Latin, C::Script_Cyrillic};
    if (code == "zh") return {C::Script_Han};
    if (code == "ja") return {C::Script_Han, C::Script_Hiragana, C::Script_Katakana};
    if (code == "ko") return {C::Script_Hangul, C::Script_Han};
    return {C::Script_Latin};
}

QString key(const QString &word)
{
    static const QRegularExpression nonWord(QStringLiteral(R"([^\p{L}\p{N}])"));
    const auto normalized = QString(word).remove(nonWord);
    return normalized.isEmpty() ? word : normalized.toLower();
}

QStringList collapseNgram(const QStringList &words, qsizetype n)
{
    const qsizetype minimum = (n == 1 ? 4 : 3);
    if (words.size() < n * minimum) return words;
    QStringList keys, out;
    keys.reserve(words.size());
    for (const auto &value : words) keys.append(key(value));
    for (qsizetype i = 0; i < words.size();) {
        qsizetype run = 1;
        while (i + (run + 1) * n <= words.size()) {
            qsizetype k = 0;
            while (k < n && keys[i+k] == keys[i + run*n + k]) ++k;
            if (k < n) break;
            ++run;
        }
        if (run < minimum) {
            out.append(words[i++]);
            continue;
        }
        for (qsizetype k = 0; k < n; ++k) out.append(words[i+k]);
        i += run*n;
        qsizetype partial = 0;
        while (i + partial < words.size() && partial < n - 1
               && keys[i + partial] == keys[i - n + partial]) ++partial;
        i += partial;
    }
    return out;
}
}

QString guardTranscript(const QString &text, const QString &language, bool enabled)
{
    if (!enabled || text.trimmed().isEmpty()) return text;
    static const QRegularExpression space(QStringLiteral(R"(\s+)"), QRegularExpression::UseUnicodePropertiesOption);
    static const QRegularExpression blankLines(QStringLiteral(R"(\n{3,})"));
    static const QSet<QString> extendedLatin{"tr","de","fr","es","it","pt","pl","cs","sk","az","uz","ms","id"};
    const auto scripts = scriptsFor(language);
    const bool extended = extendedLatin.contains(language);
    QStringList lines;
    for (const auto &line : text.split('\n')) {
        QStringList kept;
        for (const auto &rawWord : line.split(space, Qt::SkipEmptyParts)) {
            const auto word = collapseCharacters(rawWord);
            bool allowed = true;
            if (!language.isEmpty()) {
                for (const auto cp : word.toUcs4()) {
                    if (!QChar::isLetter(cp)) continue;
                    const auto script = QChar::script(cp);
                    if (script == QChar::Script_Common || script == QChar::Script_Inherited) continue;
                    if (!scripts.contains(script) || (script == QChar::Script_Latin && cp > 0x7f && !extended)) {
                        allowed = false;
                        break;
                    }
                }
            }
            if (allowed) kept.append(word);
        }
        for (qsizetype n = 1; n <= 10; ++n)
            kept = collapseNgram(kept, n);
        lines.append(kept.join(' '));
    }
    return lines.join('\n').replace(blankLines, "\n\n").trimmed();
}

TranscriptPolicy::TranscriptPolicy(bool persist)
    : persist_(persist), enabled_(!persist || QSettings().value("transcriptGuard", true).toBool())
{}

void TranscriptPolicy::setGuardEnabled(bool enabled)
{
    if (enabled_ == enabled) return;
    enabled_ = enabled;
    if (persist_) QSettings().setValue("transcriptGuard", enabled);
    emit changed();
}
