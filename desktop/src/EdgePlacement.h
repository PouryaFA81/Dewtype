// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QtGlobal>
#include <QSettings>
#include <cmath>

// The overlay is positioned in logical points, not physical pixels. Store the
// fraction of the usable vertical travel so it remains on-screen after scaling,
// display-size changes, and restarts.
namespace EdgePlacement {
inline double normalized(double value)
{
    return std::isfinite(value) ? qBound(0.0, value, 1.0) : 0.5;
}
inline double loadVertical(QSettings &settings)
{
    bool ok = false;
    const double value = settings.value("edgeVerticalPosition", 0.5).toDouble(&ok);
    return ok ? normalized(value) : 0.5;
}
inline bool loadSide(QSettings &settings, bool defaultLeft)
{
    const auto side = settings.value("edgeSide").toString();
    return side == "left" ? true : side == "right" ? false : defaultLeft;
}
inline void saveVertical(QSettings &settings, double position)
{
    settings.setValue("edgeVerticalPosition", normalized(position));
}
inline void saveSide(QSettings &settings, bool left)
{
    settings.setValue("edgeSide", left ? "left" : "right");
}
inline int travel(int height, int panelHeight)
{
    return qMax(0, height - qMax(0, panelHeight));
}
inline int topMargin(double position, int height, int panelHeight)
{
    return qRound(normalized(position) * travel(height, panelHeight));
}
inline double moved(double position, double delta, int height, int panelHeight)
{
    const auto available = travel(height, panelHeight);
    if (!available || !std::isfinite(delta)) return normalized(position);
    return normalized(normalized(position) + delta / available);
}
}
