#include "ui/about_dialog.h"

#include "core/settings/settings.h"
#include "core/theme/theme_service.h"
#include "platform/file_manager.h"
#include "ui/bug_report_dialog.h"
#include "ui/diagnostics.h"
#include "ui/icons.h"
#include "ui/links.h"
#include "ui/red_style.h"

#include <QApplication>
#include <QClipboard>
#include <QFontDatabase>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>


using namespace Qt::StringLiterals;

namespace red::ui {

namespace {
// RedW-port: credit upstream's repository; no Ktechpit website or donate link.
const QString kUpstreamUrl = u"https://github.com/keshavbhatt/red"_s;
} // namespace

AboutDialog::AboutDialog(const core::Settings& settings, core::ThemeService& theme, const QString& userAgent,
                         const QString& engineSummary, QWidget* parent)
    : QDialog(parent)
    , m_settings(settings)
    , m_theme(theme)
    , m_userAgent(userAgent)
    , m_engineSummary(engineSummary)
{
    setupUi();
}

void AboutDialog::setupUi()
{
    setWindowTitle(tr("About Red"));
    setModal(true);
    setMinimumWidth(520);
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(24, 24, 24, 18);
    root->setSpacing(14);

    auto* hero = new QHBoxLayout;
    hero->setSpacing(18);
    auto* icon = new QLabel(this);
    icon->setPixmap(icons::brand().pixmap(QSize(88, 88), devicePixelRatioF()));
    icon->setFixedSize(88, 88);
    hero->addWidget(icon, 0, Qt::AlignTop);
    auto* identity = new QVBoxLayout;
    identity->setSpacing(3);
    auto* name = new QLabel(u"Red"_s, this);
    name->setProperty("redHeading", true);
    identity->addWidget(name);
    auto* tagline = new QLabel(tr("YouTube, in a real desktop app."), this);
    identity->addWidget(tagline);
    auto* versionRow = new QHBoxLayout;
    versionRow->setSpacing(6);
    auto* version = new QLabel(tr("Version %1").arg(QApplication::applicationVersion()), this);
    version->setProperty("redMuted", true);
    versionRow->addWidget(version);
    auto* whatsNew = new QPushButton(tr("What's new"), this);
    whatsNew->setProperty("redLink", true);
    whatsNew->setCursor(Qt::PointingHandCursor);
    whatsNew->setAutoDefault(false); // a link: Enter must not open it
    connect(whatsNew, &QPushButton::clicked, this, &AboutDialog::whatsNewRequested);
    versionRow->addWidget(whatsNew);
    versionRow->addStretch(1);
    identity->addLayout(versionRow);
    identity->addSpacing(6);
    auto* author = new QLabel(
        tr("Based on Red by Keshav Bhatt · <a href=\"%1\">github.com/keshavbhatt/red</a>").arg(kUpstreamUrl),
        this);
    author->setTextFormat(Qt::RichText);
    author->setOpenExternalLinks(false);
    author->setTextInteractionFlags(Qt::TextBrowserInteraction);
    connect(author, &QLabel::linkActivated, this, [](const QString& link) { platform::openUrl(link); });
    identity->addWidget(author);
    // RedW-port: port credit (port/PORT.md).
    auto* porter = new QLabel(
        tr("Ported to Windows by Vasily Kazantsev · <a href=\"%1\">github.com/hitosu/RedW</a>")
            .arg(u"https://github.com/hitosu/RedW"_s),
        this);
    porter->setTextFormat(Qt::RichText);
    porter->setOpenExternalLinks(false);
    porter->setTextInteractionFlags(Qt::TextBrowserInteraction);
    connect(porter, &QLabel::linkActivated, this, [](const QString& link) { platform::openUrl(link); });
    identity->addWidget(porter);
    auto* disclaimer =
        new QLabel(tr("YouTube is a trademark of Google LLC. Red is an independent client and is not "
                      "affiliated with, endorsed by, or sponsored by YouTube or Google."),
                   this);
    disclaimer->setProperty("redMuted", true);
    disclaimer->setWordWrap(true);
    identity->addWidget(disclaimer);
    // The GPL's "Appropriate Legal Notices" (v3, section 5d), in one line and a link.
    // RedW-port: no accounts/licensing in the port (port/PORT.md): the port has no licence module, so the notice drops it.
    auto* legal = new QLabel(tr("Copyright 2026 Keshav Bhatt. Free software under the GNU GPL v3 or later, "
                                "with no warranty. "
                                "<a href=\"%1\">Licences</a>")
                                 .arg(links::kLicences),
                             this);
    legal->setObjectName(u"legalNotice"_s);
    legal->setProperty("redMuted", true);
    legal->setTextFormat(Qt::RichText);
    legal->setWordWrap(true);
    legal->setOpenExternalLinks(false);
    legal->setTextInteractionFlags(Qt::TextBrowserInteraction);
    connect(legal, &QLabel::linkActivated, this, [](const QString& link) { platform::openUrl(link); });
    identity->addWidget(legal);
    hero->addLayout(identity, 1);
    root->addLayout(hero);

    auto* links = new QHBoxLayout;
    links->setSpacing(8);
    const auto linkButton = [this](const QString& label, const QString& url) {
        auto* button = new QPushButton(label, this);
        connect(button, &QPushButton::clicked, this, [url] { platform::openUrl(url); });
        return button;
    };
    links->addWidget(linkButton(tr("Online guide"), links::kGuide));
    auto* report = new QPushButton(tr("Report a bug…"), this);
    connect(report, &QPushButton::clicked, this, &AboutDialog::reportBug);
    links->addWidget(report);
    // RedW-port: no Contact / Donate buttons (Ktechpit's).
    links->addStretch(1);
    root->addLayout(links);

    // RedW-port: no "More apps from Ktechpit" strip (port/PORT.md).

    auto* sep = new QFrame(this);
    sep->setProperty("redSeparator", true);
    root->addWidget(sep);

    auto* debugRow = new QHBoxLayout;
    auto* debugTitle = new QLabel(tr("Diagnostics"), this);
    debugTitle->setProperty("redSection", true);
    debugRow->addWidget(debugTitle, 1);
    auto* copy = new QPushButton(tr("Copy"), this);
    copy->setToolTip(
        tr("Copies versions, paths and recent log lines for a bug report. Your session is never included."));
    connect(copy, &QPushButton::clicked, this, &AboutDialog::copyDiagnostics);
    debugRow->addWidget(copy);
    root->addLayout(debugRow);
    m_debugText = new QPlainTextEdit(this);
    m_debugText->setReadOnly(true);
    m_debugText->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_debugText->setPlainText(buildDiagnostics(m_settings, m_userAgent, m_engineSummary, 30));
    m_debugText->setMinimumHeight(160);
    root->addWidget(m_debugText, 1);

    auto* buttons = new QHBoxLayout;
    buttons->addStretch(1);
    auto* close = new QPushButton(tr("Close"), this);
    close->setProperty("redPrimary", true);
    connect(close, &QPushButton::clicked, this, &QDialog::accept);
    buttons->addWidget(close);
    root->addLayout(buttons);
}

void AboutDialog::reportBug()
{
    auto* dialog = new BugReportDialog(m_settings, m_theme, m_userAgent, m_engineSummary, this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->show();
}

void AboutDialog::copyDiagnostics()
{
    QApplication::clipboard()->setText(buildDiagnostics(m_settings, m_userAgent, m_engineSummary));
}

} // namespace red::ui
