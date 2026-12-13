#include "AppSettings.h"

#include "PortablePaths.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>

AppSettings AppSettings::load()
{
    AppSettings settings;
    QFile file(PortablePaths::settingsFilePath());
    if (!file.exists() || !file.open(QIODevice::ReadOnly)) {
        settings.save();
        return settings;
    }

    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject()) {
        return settings;
    }

    const QJsonObject obj = doc.object();
    const QString homepage = obj.value(QStringLiteral("homepage")).toString().trimmed();
    if (!homepage.isEmpty()) {
        settings.homepage = homepage;
    }

    const QString search = obj.value(QStringLiteral("searchEngineTemplate")).toString().trimmed();
    if (!search.isEmpty()) {
        settings.searchEngineTemplate = search;
    }

    settings.wallpaperPath = obj.value(QStringLiteral("wallpaperPath")).toString().trimmed();

    const QString lang = obj.value(QStringLiteral("language")).toString().trimmed().toLower();
    if (lang == QLatin1String("en") || lang == QLatin1String("hu")) {
        settings.language = lang;
    }

    const QString theme = obj.value(QStringLiteral("theme")).toString().trimmed().toLower();
    if (theme == QLatin1String("light") || theme == QLatin1String("dark")) {
        settings.theme = theme;
    }

    const QString profileId = obj.value(QStringLiteral("activeProfileId")).toString().trimmed();
    if (!profileId.isEmpty()) {
        settings.activeProfileId = profileId;
    }

    const QString restoreMode = obj.value(QStringLiteral("sessionRestoreMode")).toString().trimmed().toLower();
    if (restoreMode == QLatin1String("ask") || restoreMode == QLatin1String("always") || restoreMode == QLatin1String("never")) {
        settings.sessionRestoreMode = restoreMode;
    }

    const QString dockMode = obj.value(QStringLiteral("rightDockMode")).toString().trimmed().toLower();
    if (dockMode == QLatin1String("always") || dockMode == QLatin1String("never") || dockMode == QLatin1String("hover")) {
        settings.rightDockMode = dockMode;
    }

    if (obj.contains(QStringLiteral("sleepTimeoutMinutes"))) {
        settings.sleepTimeoutMinutes = qMax(0, obj.value(QStringLiteral("sleepTimeoutMinutes")).toInt(15));
    }

    if (obj.contains(QStringLiteral("shieldEnabled"))) {
        settings.shieldEnabled = obj.value(QStringLiteral("shieldEnabled")).toBool(true);
    }

    if (obj.contains(QStringLiteral("showMenuBar"))) {
        settings.showMenuBar = obj.value(QStringLiteral("showMenuBar")).toBool(true);
    }

    if (obj.contains(QStringLiteral("showBookmarksBar"))) {
        settings.showBookmarksBar = obj.value(QStringLiteral("showBookmarksBar")).toBool(true);
    }

    if (obj.contains(QStringLiteral("showSpeedDial"))) {
        settings.showSpeedDial = obj.value(QStringLiteral("showSpeedDial")).toBool(true);
    }

    return settings;
}

bool AppSettings::save() const
{
    PortablePaths::ensureDirectories();

    QJsonObject obj;
    obj.insert(QStringLiteral("homepage"), homepage);
    obj.insert(QStringLiteral("searchEngineTemplate"), searchEngineTemplate);
    obj.insert(QStringLiteral("wallpaperPath"), wallpaperPath);
    obj.insert(QStringLiteral("language"), language);
    obj.insert(QStringLiteral("theme"), theme);
    obj.insert(QStringLiteral("activeProfileId"), activeProfileId);
    obj.insert(QStringLiteral("sessionRestoreMode"), sessionRestoreMode);
    obj.insert(QStringLiteral("rightDockMode"), rightDockMode);
    obj.insert(QStringLiteral("sleepTimeoutMinutes"), sleepTimeoutMinutes);
    obj.insert(QStringLiteral("shieldEnabled"), shieldEnabled);
    obj.insert(QStringLiteral("showMenuBar"), showMenuBar);
    obj.insert(QStringLiteral("showBookmarksBar"), showBookmarksBar);
    obj.insert(QStringLiteral("showSpeedDial"), showSpeedDial);

    QFile file(PortablePaths::settingsFilePath());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    file.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    return true;
}
