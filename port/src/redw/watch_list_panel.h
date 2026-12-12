// SPDX-FileCopyrightText: 2026 RedW contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// RedW port: the watch list's place in the side rail (watch_list.h), between the mini
// player and Settings. With labels: picture, title and channel; icons only: pictures.
// At least three entries tall; a shorter window scrolls the rail, as it already does.

#pragma once

class QWidget;

namespace red::core {
class ThemeService;
}

namespace redw {

/// The panel for src/ui/side_rail.cpp; it takes the rail's spare height (stretch 1).
QWidget* createWatchListPanel(red::core::ThemeService& theme, QWidget* parent);

} // namespace redw
