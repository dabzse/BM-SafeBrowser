#pragma once

#include "AppSidebar.h"
#include "RightQuickDock.h"

#include <QList>
#include <QString>

struct UserProfileItem {
    QString id;
    QString name;
    QString avatar;
    QString bannerColor;
};

/**
 * @brief Persists Sidekick/Wavebox containers, container-bound pinned apps,
 *        right-dock quick apps, and Chrome/Brave/Edge-style user profiles.
 */
class AppConfigStore {
public:
    static QList<UserProfileItem> loadUserProfiles();
    static bool saveUserProfiles(const QList<UserProfileItem>& profiles);
    static QList<UserProfileItem> defaultUserProfiles();
    static QString configFilePath();
    static QList<SidebarAppItem> loadApps();
    static bool saveApps(const QList<SidebarAppItem>& apps);
    static QList<SidebarAppItem> defaultApps();

    static QList<PinnedAppItem> loadPinnedApps();
    static bool savePinnedApps(const QList<PinnedAppItem>& apps);

    static QList<QuickAppItem> loadQuickApps();
    static bool saveQuickApps(const QList<QuickAppItem>& apps);
    static QList<QuickAppItem> defaultQuickApps();
};
