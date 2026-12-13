#include "AppConfigStore.h"

#include "PortablePaths.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

QString AppConfigStore::configFilePath()
{
    PortablePaths::ensureDirectories();
    return PortablePaths::appsFilePath();
}

QList<SidebarAppItem> AppConfigStore::defaultApps()
{
    return {
        {QStringLiteral("ws_default"), QStringLiteral("Alap"), QUrl(QStringLiteral("about:blank")), QStringLiteral("default"), QString(), QStringLiteral("#4ea1ff"), QStringLiteral("ws_default.svg"), true},
        {QStringLiteral("ws_work"), QStringLiteral("Munkahely"), QUrl(QStringLiteral("about:blank")), QStringLiteral("work"), QString(), QStringLiteral("#3ddc84"), QStringLiteral("ws_work.svg"), true},
        {QStringLiteral("ws_research"), QStringLiteral("Kutatás"), QUrl(QStringLiteral("about:blank")), QStringLiteral("research"), QString(), QStringLiteral("#ffb74d"), QStringLiteral("ws_research.svg"), true},
        {QStringLiteral("ws_social"), QStringLiteral("Közösségi"), QUrl(QStringLiteral("about:blank")), QStringLiteral("social"), QString(), QStringLiteral("#a78bfa"), QStringLiteral("ws_social.svg"), true},
        {QStringLiteral("ws_entertainment"), QStringLiteral("Szórakozás"), QUrl(QStringLiteral("about:blank")), QStringLiteral("entertainment"), QString(), QStringLiteral("#f472b6"), QStringLiteral("ws_entertainment.svg"), true},
    };
}

QList<SidebarAppItem> AppConfigStore::loadApps()
{
    QFile file(configFilePath());
    if (!file.exists() || !file.open(QIODevice::ReadOnly)) {
        const auto defaults = defaultApps();
        saveApps(defaults);
        return defaults;
    }

    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isArray()) {
        return defaultApps();
    }

    QList<SidebarAppItem> items;
    const QJsonArray arr = doc.array();
    for (const QJsonValue& val : arr) {
        if (!val.isObject()) {
            continue;
        }
        const QJsonObject obj = val.toObject();
        SidebarAppItem item;
        item.id = obj.value(QStringLiteral("id")).toString();
        item.title = obj.value(QStringLiteral("title")).toString();
        item.url = QUrl(obj.value(QStringLiteral("url")).toString());
        item.containerId = obj.value(QStringLiteral("containerId")).toString(QStringLiteral("default"));
        item.accentColor = obj.value(QStringLiteral("accentColor")).toString(QStringLiteral("#4ea1ff"));
        item.icon = obj.value(QStringLiteral("icon")).toString();
        item.enabled = obj.value(QStringLiteral("enabled")).toBool(true);
        item.mosaicIcon = obj.value(QStringLiteral("mosaicIcon")).toBool(false);
        if (!item.id.isEmpty() && !item.title.isEmpty()) {
            items.append(item);
        }
    }

    return items.isEmpty() ? defaultApps() : items;
}

bool AppConfigStore::saveApps(const QList<SidebarAppItem>& apps)
{
    QJsonArray arr;
    for (const SidebarAppItem& item : apps) {
        QJsonObject obj;
        obj.insert(QStringLiteral("id"), item.id);
        obj.insert(QStringLiteral("title"), item.title);
        obj.insert(QStringLiteral("url"), item.url.toString());
        obj.insert(QStringLiteral("containerId"), item.containerId);
        obj.insert(QStringLiteral("accentColor"), item.accentColor);
        obj.insert(QStringLiteral("icon"), item.icon);
        obj.insert(QStringLiteral("enabled"), item.enabled);
        obj.insert(QStringLiteral("mosaicIcon"), item.mosaicIcon);
        arr.append(obj);
    }

    QFile file(configFilePath());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    file.write(QJsonDocument(arr).toJson(QJsonDocument::Indented));
    return true;
}

QList<PinnedAppItem> AppConfigStore::loadPinnedApps()
{
    QList<PinnedAppItem> list;
    QFile file(PortablePaths::pinnedAppsFilePath());
    if (!file.exists() || !file.open(QIODevice::ReadOnly)) {
        return list;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isArray()) {
        return list;
    }
    for (const QJsonValue& val : doc.array()) {
        const QJsonObject obj = val.toObject();
        PinnedAppItem item;
        item.id = obj.value(QStringLiteral("id")).toString();
        item.title = obj.value(QStringLiteral("title")).toString();
        item.url = QUrl(obj.value(QStringLiteral("url")).toString());
        item.containerId = obj.value(QStringLiteral("containerId")).toString(QStringLiteral("default"));
        item.icon = obj.value(QStringLiteral("icon")).toString();
        if (!item.id.isEmpty() && !item.title.isEmpty()) {
            list.append(item);
        }
    }
    return list;
}

bool AppConfigStore::savePinnedApps(const QList<PinnedAppItem>& apps)
{
    PortablePaths::ensureDirectories();
    QJsonArray arr;
    for (const PinnedAppItem& item : apps) {
        QJsonObject obj;
        obj.insert(QStringLiteral("id"), item.id);
        obj.insert(QStringLiteral("title"), item.title);
        obj.insert(QStringLiteral("url"), item.url.toString());
        obj.insert(QStringLiteral("containerId"), item.containerId);
        obj.insert(QStringLiteral("icon"), item.icon);
        arr.append(obj);
    }
    QFile file(PortablePaths::pinnedAppsFilePath());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    file.write(QJsonDocument(arr).toJson(QJsonDocument::Indented));
    return true;
}

QList<QuickAppItem> AppConfigStore::defaultQuickApps()
{
    return {
        {QStringLiteral("qa_ddg"), QStringLiteral("DuckDuckGo"), QUrl(QStringLiteral("https://duckduckgo.com")), QStringLiteral("🔎")},
        {QStringLiteral("qa_projectpage"), QStringLiteral("Project Page"), QUrl(QStringLiteral("https://github.com/dabzse/BM-SafeBrowser")), QStringLiteral("📚")},
    };
}

QList<QuickAppItem> AppConfigStore::loadQuickApps()
{
    QFile file(PortablePaths::quickAppsFilePath());
    if (!file.exists() || !file.open(QIODevice::ReadOnly)) {
        const auto defaults = defaultQuickApps();
        saveQuickApps(defaults);
        return defaults;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isArray()) {
        return defaultQuickApps();
    }
    QList<QuickAppItem> list;
    for (const QJsonValue& val : doc.array()) {
        const QJsonObject obj = val.toObject();
        QuickAppItem item;
        item.id = obj.value(QStringLiteral("id")).toString();
        item.title = obj.value(QStringLiteral("title")).toString();
        item.url = QUrl(obj.value(QStringLiteral("url")).toString());
        item.icon = obj.value(QStringLiteral("icon")).toString();
        if (!item.id.isEmpty() && !item.title.isEmpty()) {
            list.append(item);
        }
    }
    return list.isEmpty() ? defaultQuickApps() : list;
}

bool AppConfigStore::saveQuickApps(const QList<QuickAppItem>& apps)
{
    PortablePaths::ensureDirectories();
    QJsonArray arr;
    for (const QuickAppItem& item : apps) {
        QJsonObject obj;
        obj.insert(QStringLiteral("id"), item.id);
        obj.insert(QStringLiteral("title"), item.title);
        obj.insert(QStringLiteral("url"), item.url.toString());
        obj.insert(QStringLiteral("icon"), item.icon);
        arr.append(obj);
    }
    QFile file(PortablePaths::quickAppsFilePath());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    file.write(QJsonDocument(arr).toJson(QJsonDocument::Indented));
    return true;
}

QList<UserProfileItem> AppConfigStore::defaultUserProfiles()
{
    return {
        {QStringLiteral("default"), QStringLiteral("Alap profil"), QStringLiteral("👤"), QStringLiteral("#0d47a1")},
    };
}

QList<UserProfileItem> AppConfigStore::loadUserProfiles()
{
    QFile file(PortablePaths::profilesFilePath());
    if (!file.exists() || !file.open(QIODevice::ReadOnly)) {
        const auto defaults = defaultUserProfiles();
        saveUserProfiles(defaults);
        return defaults;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isArray()) {
        return defaultUserProfiles();
    }
    QList<UserProfileItem> list;
    for (const QJsonValue& val : doc.array()) {
        const QJsonObject obj = val.toObject();
        UserProfileItem item{
            obj.value(QStringLiteral("id")).toString(),
            obj.value(QStringLiteral("name")).toString(),
            obj.value(QStringLiteral("avatar")).toString(QStringLiteral("👤")),
            obj.value(QStringLiteral("bannerColor")).toString(QStringLiteral("#0d47a1"))
        };
        if (!item.id.isEmpty() && !item.name.isEmpty()) {
            list.append(item);
        }
    }
    return list.isEmpty() ? defaultUserProfiles() : list;
}

bool AppConfigStore::saveUserProfiles(const QList<UserProfileItem>& profiles)
{
    PortablePaths::ensureDirectories();
    QJsonArray arr;
    for (const UserProfileItem& item : profiles) {
        QJsonObject obj;
        obj.insert(QStringLiteral("id"), item.id);
        obj.insert(QStringLiteral("name"), item.name);
        obj.insert(QStringLiteral("avatar"), item.avatar);
        obj.insert(QStringLiteral("bannerColor"), item.bannerColor);
        arr.append(obj);
    }
    QFile file(PortablePaths::profilesFilePath());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    file.write(QJsonDocument(arr).toJson(QJsonDocument::Indented));
    return true;
}
