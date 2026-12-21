// SPDX-License-Identifier: GPL-3.0-or-later
#include "TranscriptGuard.h"
#include "LocalProfiles.h"
#include "DictationHistory.h"
#include <QCoreApplication>
#include <QFile>
#include <QTextStream>
#include <QSettings>
#include <QTemporaryDir>
#include <cstdio>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (argc != 2) return 2;
    QFile fixture(QString::fromLocal8Bit(argv[1]));
    if (!fixture.open(QIODevice::ReadOnly | QIODevice::Text)) return 2;
    QTextStream in(&fixture);
    int count = 0;
    while (!in.atEnd()) {
        const auto values = in.readLine().split('\t');
        if (values.size() != 3) return 2;
        ++count;
        const auto result = guardTranscript(values[1], values[0]);
        if (result != values[2] || guardTranscript(values[1], values[0], false) != values[1]) {
            std::fprintf(stderr, "Failed row %d (got '%s')\n", count, qPrintable(result));
            return 1;
        }
    }
    TranscriptPolicy policy(false);
    if (!policy.saveSnippet("my email", "user@example.test") ||
        !policy.saveSnippet("sig", QStringLiteral("Best regards,\nAlex")) ||
        !policy.saveSnippet(QStringLiteral("آدرس"), QStringLiteral("تهران")) ||
        !policy.saveSnippet(QStringLiteral("آدرس کامل"), QStringLiteral("تهران، خیابان ولیعصر"))) return 3;
    const QString english = "Send it to My Email and check signal before sig.";
    if (policy.dictation(english, "en") != QStringLiteral("Send it to user@example.test and check signal before Best regards,\nAlex.") ||
        policy.dictation(QStringLiteral("لطفاً به آدرس کامل بفرستید."), "fa") !=
             QStringLiteral("لطفاً به تهران، خیابان ولیعصر بفرستید.")) return 3;
    if (policy.saveSnippet("sig", "unintended overwrite") || !policy.saveSnippet("Sig", QStringLiteral(R"(from \\1)"), 1) ||
        expandSnippets("sig signal", policy.snippets()) != QStringLiteral(R"(from \\1 signal)")) return 3;
    policy.removeSnippet(1);
    if (expandSnippets("sig", policy.snippets()) != "sig" ||
        policy.saveSnippet("", "no") || policy.saveSnippet("newline\ntrigger", "no") ||
        policy.saveSnippet("sig", QString(1025, 'x'))) return 3;
    if (!policy.saveSnippet("sig", QString(1024, 'x'))) return 3;
    const auto busy = QString("sig ").repeated(40);
    if (expandSnippets(busy, policy.snippets()) != busy) return 3;
    QTemporaryDir settings;
    if (!settings.isValid()) return 3;
    app.setOrganizationName("DewtypeQA");
    app.setApplicationName("SnippetPersistence");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());
    {
        TranscriptPolicy save(true);
        save.setGuardEnabled(false);
        if (!save.saveSnippet("my signoff", "Thanks, Alex")) return 3;
    }
    {
        TranscriptPolicy reload(true);
        if (reload.guardEnabled() || reload.dictation("My signoff", "en") != "Thanks, Alex") return 3;
        reload.removeSnippet(0);
    }
    if (!TranscriptPolicy(true).snippets().isEmpty()) return 3;
    {
        LocalProfiles profiles(true);
        if (profiles.selection() != "en" || !profiles.save(" French Office  ", "fr") ||
            profiles.save("French OFFICE", "en") || profiles.save("Invalid", "xx") ||
            !profiles.save("Persian Work", "fa") ||
            !profiles.save("French Office", "fr", 0)) return 4;
        profiles.use(1);
        if (profiles.selection() != "fa") return 4;
    }
    {
        LocalProfiles restored(true);
        if (restored.selection() != "fa" || restored.entries().size() != 2) return 4;
        restored.use(0);
        if (restored.selection() != "fr") return 4;
        restored.remove(0);
        restored.remove(0);
    }
    if (!LocalProfiles(true).entries().isEmpty() || LocalProfiles(false).selection() != "en") return 4;
    const auto historyPath = settings.filePath("history.json");
    {
        DictationHistory local(historyPath);
        local.add("not recorded by default");
        if (QFile::exists(historyPath)) return 5;
        local.setEnabled(true);
        local.add("synthetic first");
        local.add(QStringLiteral("نمونهٔ فارسی"));
        if (local.entries().size() != 2 || !local.problem().isEmpty()) return 5;
    }
    {
        DictationHistory local(historyPath);
        if (local.enabled() || local.entries().size() != 2 ||
            local.entries().at(0).toMap().value("text").toString() != QStringLiteral("نمونهٔ فارسی")) return 5;
        local.remove(1);
        if (local.entries().size() != 1) return 5;
        local.clear();
        if (QFile::exists(historyPath) || !local.entries().isEmpty()) return 5;
    }
    std::printf("%d shared transcript guard checks\n", count);
    return count ? 0 : 2;
}
