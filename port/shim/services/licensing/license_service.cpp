// SPDX-FileCopyrightText: 2026 RedW contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "services/licensing/license_service.h"

namespace red::services {

LicenseService::LicenseService(core::Settings& settings, QObject* parent)
    : QObject(parent)
{
    Q_UNUSED(settings)
}

LicenseService::~LicenseService() = default;

} // namespace red::services
