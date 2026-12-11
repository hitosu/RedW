// SPDX-FileCopyrightText: 2026 RedW contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// RedW port shim (port/PORT.md). Upstream's file at this include path belongs to
// the Ktechpit licensing module, which a fork may not ship. core::Settings still
// stores this value type, so the shim keeps the type alone; nothing in the port
// counts downloads.

#pragma once

#include <QString>

namespace red::core {

struct DailyAllowance
{
    QString day;
    int used = 0;
};

} // namespace red::core
