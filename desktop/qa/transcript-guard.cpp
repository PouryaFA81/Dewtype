// SPDX-License-Identifier: GPL-3.0-or-later
#include "TranscriptGuard.h"
#include <QCoreApplication>
#include <QFile>
#include <QTextStream>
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
    std::printf("%d shared transcript guard checks\n", count);
    return count ? 0 : 2;
}
