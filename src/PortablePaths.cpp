#include "PortablePaths.h"

#include <QCoreApplication>
#include <QDir>

QString PortablePaths::rootDir()
{
    return QCoreApplication::applicationDirPath();
}

QString PortablePaths::dataDir()
{
    return QDir(rootDir()).filePath(QStringLiteral("data"));
}

QString PortablePaths::containersDir()
{
    return QDir(dataDir()).filePath(QStringLiteral("containers"));
}

QString PortablePaths::faviconsDir()
{
    return QDir(dataDir()).filePath(QStringLiteral("favicons"));
}

QString PortablePaths::avatarsDir()
{
    return QDir(dataDir()).filePath(QStringLiteral("avatars"));
}

QString PortablePaths::listsDir()
{
    return QDir(dataDir()).filePath(QStringLiteral("lists"));
}

QString PortablePaths::fontsDir()
{
    return QDir(rootDir()).filePath(QStringLiteral("fonts"));
}

QString PortablePaths::iconsDir()
{
    return QDir(rootDir()).filePath(QStringLiteral("icons"));
}

QString PortablePaths::wallpapersDir()
{
    return QDir(rootDir()).filePath(QStringLiteral("wallpapers"));
}

QString PortablePaths::extensionsDir()
{
    return QDir(rootDir()).filePath(QStringLiteral("extensions"));
}

QString PortablePaths::pluginsDir()
{
    return QDir(rootDir()).filePath(QStringLiteral("plugins"));
}

QString PortablePaths::capturesDir()
{
    return QDir(rootDir()).filePath(QStringLiteral("captures"));
}

QString PortablePaths::downloadsDir()
{
    return QDir(rootDir()).filePath(QStringLiteral("downloads"));
}

QString PortablePaths::settingsFilePath()
{
    return QDir(dataDir()).filePath(QStringLiteral("settings.json"));
}

QString PortablePaths::profilesFilePath()
{
    return QDir(dataDir()).filePath(QStringLiteral("profiles.json"));
}

QString PortablePaths::appsFilePath()
{
    return QDir(dataDir()).filePath(QStringLiteral("apps.json"));
}

QString PortablePaths::pinnedAppsFilePath()
{
    return QDir(dataDir()).filePath(QStringLiteral("pinned_apps.json"));
}

QString PortablePaths::quickAppsFilePath()
{
    return QDir(dataDir()).filePath(QStringLiteral("quick_apps.json"));
}

QString PortablePaths::commentsFilePath()
{
    return QDir(dataDir()).filePath(QStringLiteral("comments.json"));
}

QString PortablePaths::blocklistFilePath()
{
    return QDir(dataDir()).filePath(QStringLiteral("blocklist.txt"));
}

QString PortablePaths::passwordsFilePath()
{
    return QDir(dataDir()).filePath(QStringLiteral("passwords.json"));
}

QString PortablePaths::bookmarksFilePath()
{
    return QDir(dataDir()).filePath(QStringLiteral("bookmarks.json"));
}

QString PortablePaths::readingListFilePath()
{
    return QDir(dataDir()).filePath(QStringLiteral("reading_list.json"));
}

QString PortablePaths::sessionFilePath()
{
    return QDir(dataDir()).filePath(QStringLiteral("session.json"));
}

void PortablePaths::ensureDirectories()
{
    QDir().mkpath(dataDir());
    QDir().mkpath(containersDir());
    QDir().mkpath(faviconsDir());
    QDir().mkpath(avatarsDir());
    QDir().mkpath(listsDir());
    QDir().mkpath(fontsDir());
    QDir().mkpath(iconsDir());
    QDir().mkpath(wallpapersDir());
    QDir().mkpath(extensionsDir());
    QDir().mkpath(pluginsDir());
    QDir().mkpath(capturesDir());
    QDir().mkpath(downloadsDir());
}
