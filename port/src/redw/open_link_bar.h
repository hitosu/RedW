// SPDX-FileCopyrightText: 2026 RedW contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// RedW port: "Open link…" (Ctrl+L, and the More menu). The app has no address bar, so a small
// one drops over the top of the page, as Ctrl+L does in a browser: it starts with the page's
// address selected, Enter opens a YouTube link (or a bare video id) in the app, Esc or a click
// back on the page closes it.

#pragma once

#include <QString>

#include <functional>

class QMenu;
class QWidget;

namespace red::core {
class ThemeService;
}

namespace redw {

/// Adds "Open link…" (Ctrl+L, on the whole window) to `menu`; the bar floats over `view`.
/// `open` gets a YouTube URL (the window's openUrl).
void addOpenLinkAction(QMenu* menu, QWidget* view, red::core::ThemeService& theme,
                       std::function<void(const QString&)> open);

/// What the bar opens for `text`: a YouTube URL, https added when missing; a bare 11-character
/// video id becomes its watch page. Empty: not a YouTube link.
[[nodiscard]] QString youTubeUrlFromInput(const QString& text);

} // namespace redw
