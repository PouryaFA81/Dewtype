// SPDX-License-Identifier: GPL-3.0-or-later
#include "DesktopUpdates.h"

int main()
{
    if (DesktopUpdates::parseVersion(R"({"version":"0.1.0","tag":"desktop-v0.1.0"})") != "0.1.0") return 1;
    for (const QByteArray invalid : {
        QByteArray(R"({"version":"0.6.1","tag":"v0.6.1"})"),
        QByteArray(R"({"version":"0.01.0","tag":"desktop-v0.01.0"})"),
        QByteArray(R"({"version":"1.2.3/other","tag":"desktop-v1.2.3/other"})"),
        QByteArray(R"({"version":"1.2.3\n","tag":"desktop-v1.2.3\n"})"),
        QByteArray(R"({"version":1,"tag":"desktop-v1"})"),
        QByteArray(1025, ' '),
        QByteArray("not JSON")}) {
        if (!DesktopUpdates::parseVersion(invalid).isEmpty()) return 2;
    }
    return 0;
}
