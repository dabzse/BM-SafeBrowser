#pragma once

#include <QString>

/**
 * @brief Centralizes all portable directory paths relative to the executable.
 *
 * No user data is written to ~/.local/share or ~/.config; everything lives
 * beside the `bm_safebrowser` binary so the entire folder can be moved/copied.
 */
class PortablePaths {
public:
    static QString rootDir();
    static QString dataDir();
    static QString containersDir();
    static QString faviconsDir();
    static QString avatarsDir();
    static QString listsDir();
    static QString fontsDir();
    static QString iconsDir();
    static QString wallpapersDir();
    static QString extensionsDir();
    static QString pluginsDir();
    static QString capturesDir();
    static QString downloadsDir();

    static QString settingsFilePath();
    static QString profilesFilePath();
    static QString appsFilePath();
    static QString pinnedAppsFilePath();
    static QString quickAppsFilePath();
    static QString commentsFilePath();
    static QString blocklistFilePath();
    static QString passwordsFilePath();
    static QString bookmarksFilePath();
    static QString readingListFilePath();
    static QString sessionFilePath();

    static void ensureDirectories();
};
