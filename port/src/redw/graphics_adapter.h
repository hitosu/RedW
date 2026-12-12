// SPDX-FileCopyrightText: 2026 RedW contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QString>

namespace redw {

/// A hardware graphics adapter (Windows, DXGI order; software adapters left out).
struct GraphicsAdapter
{
    QString name;
    int index = -1; ///< DXGI EnumAdapters1 index, what QT_D3D_ADAPTER_INDEX takes
    qint32 luidHigh = 0;
    quint32 luidLow = 0;
    bool highPerformance = false; ///< the one Windows calls high-performance
};

/// The machine's hardware adapters; empty on other systems.
[[nodiscard]] QList<GraphicsAdapter> graphicsAdapters();

/// Settings key (advanced group, next to hardware acceleration): the chosen adapter's
/// name; missing or empty means automatic, the high-performance adapter.
inline constexpr auto kGraphicsAdapterKey = "advanced/graphicsAdapter";

/// Puts Qt's renderer and the web engine on one adapter when the machine has two or
/// more: `choice` by name, else the high-performance one. Qt alone would draw on the
/// first adapter DXGI lists (often the integrated GPU), where video pages flicker while
/// the mouse moves over the unfocused window (port/PORT.md). Call before the application object exists. Returns what was done,
/// for the log; empty when nothing applies. A QT_D3D_ADAPTER_INDEX set by the user wins.
QString applyGraphicsAdapter(const QString& choice);

/// The stored choice (empty: automatic) and its setter, for the Settings page; they use
/// the application's own settings store, so call them once the application exists.
[[nodiscard]] QString graphicsAdapterChoice();
void setGraphicsAdapterChoice(const QString& name);

} // namespace redw
