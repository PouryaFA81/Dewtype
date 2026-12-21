// SPDX-License-Identifier: GPL-3.0-or-later
#include "TranscriptGuard.h"
#include <QRegularExpression>
#include <QSet>
#include <QSettings>
#include <QStringList>
#include <algorithm>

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

namespace {
constexpr qsizetype maxSnippets = 48, maxTrigger = 80, maxExpansion = 1024, maxResult = 32000;
bool validSnippet(const QString &trigger, const QString &expansion)
{
    return !trigger.isEmpty() && trigger.size() <= maxTrigger && !trigger.contains('\n') &&
           !trigger.contains('\r') && !expansion.trimmed().isEmpty() && expansion.size() <= maxExpansion;
}
}

QString expandSnippets(const QString &text, const QVariantList &snippets)
{
    if (text.size() > maxResult || snippets.isEmpty()) return text;
    QList<QPair<QString, QString>> ordered;
    for (const auto &value : snippets) {
        const auto item = value.toMap();
        auto trigger = item.value("trigger").toString().trimmed();
        auto expansion = item.value("expansion").toString();
        if (validSnippet(trigger, expansion)) ordered.append({trigger, expansion});
        if (ordered.size() == maxSnippets) break;
    }
    std::stable_sort(ordered.begin(), ordered.end(), [](const auto &a, const auto &b) {
        return a.first.size() > b.first.size();
    });
    QString result = text;
    for (const auto &[trigger, expansion] : ordered) {
        const QRegularExpression rule("(?<![\\p{L}\\p{N}])" + QRegularExpression::escape(trigger) +
            "(?![\\p{L}\\p{N}])", QRegularExpression::CaseInsensitiveOption);
        auto matches = rule.globalMatch(result);
        if (!matches.hasNext()) continue;
        QString expanded;
        qsizetype cursor = 0;
        bool overflow = false;
        while (matches.hasNext()) {
            const auto match = matches.next();
            const auto before = match.capturedStart() - cursor;
            if (expanded.size() + before + expansion.size() > maxResult) {
                overflow = true;
                break;
            }
            expanded += QStringView(result).sliced(cursor, before);
            expanded += expansion;
            cursor = match.capturedEnd();
        }
        if (!overflow && expanded.size() + result.size() - cursor <= maxResult) {
            expanded += QStringView(result).sliced(cursor);
            result = std::move(expanded);
        }
    }
    return result;
}

TranscriptPolicy::TranscriptPolicy(bool persist)
    : persist_(persist), enabled_(!persist || QSettings().value("transcriptGuard", true).toBool())
{
    if (persist_) {
        for (const auto &item : QSettings().value("dictationSnippets").toList()) {
            const auto fields = item.toMap();
            if (validSnippet(fields.value("trigger").toString(), fields.value("expansion").toString()))
                snippets_.append(item);
            if (snippets_.size() == maxSnippets) break;
        }
    }
}

void TranscriptPolicy::setGuardEnabled(bool enabled)
{
    if (enabled_ == enabled) return;
    enabled_ = enabled;
    if (persist_) QSettings().setValue("transcriptGuard", enabled);
    emit changed();
}


bool TranscriptPolicy::saveSnippet(const QString &trigger, const QString &expansion, int replace)
{
    const auto word = trigger.trimmed();
    if (!validSnippet(word, expansion) || replace < -1 || replace >= snippets_.size()) return false;
    for (qsizetype index = 0; index < snippets_.size(); ++index) {
        if (!word.compare(snippets_[index].toMap().value("trigger").toString(), Qt::CaseInsensitive)) {
            if (replace != index) return false;
            break;
        }
    }
    const QVariantMap value{{"trigger", word}, {"expansion", expansion}};
    if (replace >= 0) snippets_[replace] = value;
    else if (snippets_.size() < maxSnippets) snippets_.append(value);
    else return false;
    saveSnippets();
    return true;
}

void TranscriptPolicy::removeSnippet(int index)
{
    if (index < 0 || index >= snippets_.size()) return;
    snippets_.removeAt(index);
    saveSnippets();
}

void TranscriptPolicy::saveSnippets()
{
    if (persist_) {
        QSettings settings;
        if (snippets_.isEmpty()) settings.remove("dictationSnippets");
        else settings.setValue("dictationSnippets", snippets_);
    }
    emit changed();
}
