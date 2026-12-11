#include "platform/file_manager.h"

#include <QDesktopServices>
#include <QFileInfo>
#include <QUrl>

namespace red::platform {

bool openDirectory(const QString& directory)
{
    return QDesktopServices::openUrl(QUrl::fromLocalFile(directory));
}

bool revealInFileManager(const QString& filePath)
{
    return openDirectory(QFileInfo(filePath).absolutePath());
}

bool openFile(const QString& filePath)
{
    return QDesktopServices::openUrl(QUrl::fromLocalFile(filePath));
}

bool openUrl(const QString& url)
{
    // RedW-port: only web and mail links reach the OS. On Windows any registered scheme
    // (search-ms:, ms-*:, custom protocol handlers) would otherwise launch from a page link.
    const QUrl target(url);
    const QString scheme = target.scheme().toLower();
    if (scheme != QLatin1String("http") && scheme != QLatin1String("https")
        && scheme != QLatin1String("mailto")) {
        return false;
    }
    return QDesktopServices::openUrl(target);
}

} // namespace red::platform
