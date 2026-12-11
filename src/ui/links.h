#pragma once

#include <QString>

/// Public web addresses the app points people at (the public repository:
/// guide, issues, changelog, licences).
namespace red::ui::links {

// RedW-port: the port's repository; no contact email (its UI is removed). port/PORT.md
inline const QString kGuide = QStringLiteral("https://github.com/hitosu/RedW/blob/master/GUIDE.md");
inline const QString kContact;
inline const QString kIssues = QStringLiteral("https://github.com/hitosu/RedW/issues");
inline const QString kLicences = QStringLiteral("https://github.com/hitosu/RedW/blob/master/LICENSING.md");
inline const QString kChangelog =
    QStringLiteral("https://github.com/hitosu/RedW/blob/master/CHANGELOG.md");

} // namespace red::ui::links
