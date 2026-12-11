// SPDX-FileCopyrightText: 2026 RedW contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui/account_dialog.h"

#include <QDialogButtonBox>
#include <QLabel>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace red::ui {

AccountDialog::AccountDialog(services::LicenseService& license, const core::ThemeService& theme,
                             QWidget* parent)
    : QDialog(parent)
{
    Q_UNUSED(license)
    Q_UNUSED(theme)
    setWindowTitle(tr("About this build"));

    auto* text = new QLabel(
        tr("<p>This is <b>RedW</b>, a community Windows port of Red, built from the "
           "open-source code.</p>"
           "<p>It has no accounts, plans or limits: every feature is available.</p>"
           "<p>Red itself is made by Ktechpit: "
           "<a href=\"https://github.com/keshavbhatt/red\">github.com/keshavbhatt/red</a>.</p>"),
        this);
    text->setTextFormat(Qt::RichText);
    text->setWordWrap(true);
    text->setOpenExternalLinks(true);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto* layout = new QVBoxLayout(this);
    layout->addWidget(text);
    layout->addWidget(buttons);
    resize(420, sizeHint().height());
}

} // namespace red::ui
