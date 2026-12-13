#pragma once

#include <QString>

struct AppSettings {
    QString homepage = QStringLiteral("about:blank");
    QString searchEngineTemplate = QStringLiteral("https://duckduckgo.com/?q=%1");
    QString wallpaperPath;
    QString language = QStringLiteral("hu");
    QString theme = QStringLiteral("dark");
    QString activeProfileId = QStringLiteral("default");
    QString sessionRestoreMode = QStringLiteral("ask"); // "ask" | "always" | "never"
    QString rightDockMode = QStringLiteral("always");     // "always" | "never" | "hover"
    int sleepTimeoutMinutes = 15;
    bool shieldEnabled = true;
    bool showMenuBar = true;
    bool showBookmarksBar = true;
    bool showSpeedDial = true;

    static AppSettings load();
    bool save() const;
};
