// SPDX-License-Identifier: GPL-3.0-or-later
#include "EdgePlacement.h"
#include <limits>
#include <QTemporaryDir>
#include <cstdio>
int main()
{
    using namespace EdgePlacement;
    if (topMargin(0.5, 1000, 191) != 405 ||
        topMargin(0.0, 1000, 191) != 0 ||
        topMargin(1.0, 1000, 191) != 809 ||
        topMargin(0.9, 150, 191) != 0 ||
        moved(0.5, 10000, 1000, 191) != 1.0 ||
        moved(0.5, -10000, 1000, 191) != 0.0 ||
        !qFuzzyCompare(moved(0.5, 100, 991, 191), 0.625) ||
        !qFuzzyCompare(moved(0.5, 10, 100, 191), 0.5) ||
        normalized(std::numeric_limits<double>::quiet_NaN()) != 0.5 ||
        topMargin(0.75, 600, 191) != 307) {
        std::fputs("Edge placement regression.\n", stderr);
        return 1;
    }
    QTemporaryDir dir;
    if (!dir.isValid()) return 2;
    const auto file = dir.filePath("edge.ini");
    {
        QSettings settings(file, QSettings::IniFormat);
        if (loadVertical(settings) != 0.5 || loadSide(settings, false)) return 3;
        saveVertical(settings, 0.75);
        saveSide(settings, true);
        settings.sync();
    }
    {
        QSettings settings(file, QSettings::IniFormat);
        if (loadVertical(settings) != 0.75 || !loadSide(settings, false)) return 4;
        settings.setValue("edgeVerticalPosition", "invalid");
        settings.setValue("edgeSide", "invalid");
        if (loadVertical(settings) != 0.5 || !loadSide(settings, true)) return 5;
    }
    return 0;
}
