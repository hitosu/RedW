// SPDX-FileCopyrightText: 2026 RedW contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// RedW port: one GPU for Qt and the web engine on machines with two (graphics_adapter.h).
//
// Measured on an Intel Iris Xe + RTX 3070 Ti laptop with a video playing and the mouse
// over the unfocused window (dark-frame jumps in 500 frames): Qt on the Intel adapter
// (its default) with the web engine on its own choice: 43 and 6; both pinned to the
// Intel adapter: 42; Qt on the RTX: 0, 0, 0 and 0 (the last two with both pinned).
// Qt WebEngine hands Chromium Qt's adapter (--use-adapter-luid) only for Qt Quick on
// Direct3D 11, not for a widgets app, so RedW pins both itself.

#include "redw/graphics_adapter.h"

#include <QByteArray>
#include <QLoggingCategory>
#include <QSettings>
#include <QtGlobal>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <dxgi1_6.h>
#include <windows.h>
#include <wrl/client.h>
#endif

namespace redw {

namespace {
Q_LOGGING_CATEGORY(lcGraphics, "redw.graphics")
} // namespace

QList<GraphicsAdapter> graphicsAdapters()
{
    QList<GraphicsAdapter> out;
#ifdef Q_OS_WIN
    using Microsoft::WRL::ComPtr;
    ComPtr<IDXGIFactory1> factory;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) {
        return out;
    }
    LUID preferred{};
    bool havePreferred = false;
    ComPtr<IDXGIFactory6> factory6;
    if (SUCCEEDED(factory.As(&factory6))) {
        ComPtr<IDXGIAdapter1> high;
        if (SUCCEEDED(factory6->EnumAdapterByGpuPreference(0, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE,
                                                           IID_PPV_ARGS(&high)))) {
            DXGI_ADAPTER_DESC1 desc{};
            if (SUCCEEDED(high->GetDesc1(&desc))) {
                preferred = desc.AdapterLuid;
                havePreferred = true;
            }
        }
    }
    ComPtr<IDXGIAdapter1> adapter;
    for (UINT i = 0; factory->EnumAdapters1(i, adapter.ReleaseAndGetAddressOf()) != DXGI_ERROR_NOT_FOUND; ++i) {
        DXGI_ADAPTER_DESC1 desc{};
        if (FAILED(adapter->GetDesc1(&desc)) || (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0) {
            continue;
        }
        GraphicsAdapter a;
        a.name = QString::fromWCharArray(desc.Description).trimmed();
        a.index = static_cast<int>(i);
        a.luidHigh = static_cast<qint32>(desc.AdapterLuid.HighPart);
        a.luidLow = static_cast<quint32>(desc.AdapterLuid.LowPart);
        a.highPerformance = havePreferred && desc.AdapterLuid.LowPart == preferred.LowPart &&
                            desc.AdapterLuid.HighPart == preferred.HighPart;
        out << a;
    }
#endif
    return out;
}

QString applyGraphicsAdapter(const QString& choice)
{
#ifdef Q_OS_WIN
    if (qEnvironmentVariableIsSet("QT_D3D_ADAPTER_INDEX")) {
        qCInfo(lcGraphics) << "graphics adapter: QT_D3D_ADAPTER_INDEX set outside RedW, left alone";
        return QStringLiteral("QT_D3D_ADAPTER_INDEX set by the user");
    }
    const QList<GraphicsAdapter> adapters = graphicsAdapters();
    if (adapters.size() < 2) {
        return {};
    }
    const GraphicsAdapter* picked = nullptr;
    for (const GraphicsAdapter& a : adapters) {
        if (!choice.isEmpty() && a.name == choice) {
            picked = &a;
        }
    }
    const bool automatic = picked == nullptr;
    if (automatic) {
        for (const GraphicsAdapter& a : adapters) {
            if (a.highPerformance) {
                picked = &a;
            }
        }
    }
    if (picked == nullptr) {
        picked = &adapters.first();
    }
    qputenv("QT_D3D_ADAPTER_INDEX", QByteArray::number(picked->index));
    // Chromium reads "<high>,<low>" in decimal (ui/gl/gl_display.cc). A value the user put
    // into QTWEBENGINE_CHROMIUM_FLAGS stays.
    QByteArray flags = qgetenv("QTWEBENGINE_CHROMIUM_FLAGS");
    if (!flags.contains("--use-adapter-luid")) {
        flags += " --use-adapter-luid=";
        flags += QByteArray::number(picked->luidHigh);
        flags += ',';
        flags += QByteArray::number(picked->luidLow);
        flags = flags.trimmed();
        qputenv("QTWEBENGINE_CHROMIUM_FLAGS", flags);
    }
    const QString what = QStringLiteral("%1 (adapter %2%3)")
                             .arg(picked->name)
                             .arg(picked->index)
                             .arg(automatic ? QStringLiteral(", automatic") : QStringLiteral(", chosen in Settings"));
    qCInfo(lcGraphics) << "graphics adapter:" << what;
    return what;
#else
    Q_UNUSED(choice);
    return {};
#endif
}

QString graphicsAdapterChoice()
{
    return QSettings().value(QLatin1String(kGraphicsAdapterKey)).toString();
}

void setGraphicsAdapterChoice(const QString& name)
{
    QSettings store;
    if (name.isEmpty()) {
        store.remove(QLatin1String(kGraphicsAdapterKey));
    } else {
        store.setValue(QLatin1String(kGraphicsAdapterKey), name);
    }
}

} // namespace redw
