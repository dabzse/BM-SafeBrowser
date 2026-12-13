#pragma once

#include <QList>
#include <QPoint>
#include <QSet>
#include <QString>
#include <QUrl>
#include <QWidget>

class QButtonGroup;
class QTimer;
class QToolButton;
class QVBoxLayout;

struct SidebarAppItem {
    QString id;
    QString title;
    QUrl url;
    QString containerId;
    QString badgeText;
    QString accentColor;
    QString icon;
    bool enabled = true;
    bool mosaicIcon = false;
};

struct PinnedAppItem {
    QString id;
    QString title;
    QUrl url;
    QString containerId;
    QString icon;
};

/**
 * @brief Sidekick + Wavebox inspired left dock:
 *        - Top: up to 5 isolated containers (with hover live-preview, 2x2 mosaic option, badges, lock)
 *        - Separator
 *        - Middle: web apps bound to the active container (running dot, drag reorder, Alt+click Split)
 *        - Bottom: Add Workspace, DND Bell, Container Lock, Compact Mode, Settings
 */
class AppSidebar : public QWidget {
    Q_OBJECT

public:
    static constexpr int kMaxWorkspaces = 5;

    explicit AppSidebar(QWidget* parent = nullptr);

    void addApp(const SidebarAppItem& item);
    void removeApp(const QString& appId);
    void updateApp(const QString& appId, const QString& newTitle, const QString& newIcon);
    void setAppEnabled(const QString& appId, bool enabled);
    const QList<SidebarAppItem>& items() const { return m_items; }

    void setActiveApp(const QString& appId);
    void setUnreadBadge(const QString& appId, const QString& badgeText);
    void setCompactModeChecked(bool checked);
    void setGlobalDndChecked(bool checked);
    void setLockedContainers(const QSet<QString>& lockedIds);

    // Container-bound pinned apps
    void setPinnedApps(const QList<PinnedAppItem>& apps);
    void addPinnedApp(const PinnedAppItem& app);
    void updatePinnedAppIcon(const QString& pinnedId, const QString& iconPath);
    void setRunningPinnedApps(const QSet<QString>& runningPinnedIds);
    const QList<PinnedAppItem>& pinnedApps() const { return m_pinnedApps; }
    void setActiveContainer(const QString& containerId);

    static QString resolveIconPath(const QString& iconName);

signals:
    void appActivated(const SidebarAppItem& item);
    void newTabInAppRequested(const SidebarAppItem& item);
    void appRenamed(const QString& appId, const QString& newTitle, const QString& newIcon);
    void appEnabledChanged(const QString& appId, bool enabled);
    void appMosaicChanged(const QString& appId, bool mosaic);
    void appRemoved(const QString& appId);
    void addAppRequested();

    void containerPreviewRequested(const QString& containerId, const QPoint& anchorRightTop);
    void pinnedAppPreviewRequested(const QString& pinnedId, const QPoint& anchorRightTop);

    void pinnedAppActivated(const PinnedAppItem& app);
    void pinnedAppSplitRequested(const PinnedAppItem& app);
    void addPinnedAppRequested(const QString& containerId);
    void pinnedAppRemoved(const QString& pinnedId);
    void pinnedAppsReordered();

    void globalDndToggled(bool enabled);
    void containerLockToggled(const QString& containerId);
    void compactModeRequested();
    void settingsRequested();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    void applyButtonVisual(QToolButton* btn, const SidebarAppItem& item);
    void applyPinnedButtonVisual(QToolButton* btn, const PinnedAppItem& app);
    void refreshContainerVisualsForId(const QString& containerId);
    void rebuildPinnedAppsSection();
    QIcon buildMosaicIcon(const QString& containerId) const;

    QVBoxLayout* m_appsLayout = nullptr;
    QVBoxLayout* m_pinnedLayout = nullptr;
    QButtonGroup* m_buttonGroup = nullptr;
    QToolButton* m_compactBtn = nullptr;
    QToolButton* m_dndBtn = nullptr;
    QToolButton* m_lockBtn = nullptr;
    QToolButton* m_addBtn = nullptr;
    QToolButton* m_addPinnedBtn = nullptr;

    QTimer* m_hoverTimer = nullptr;
    QToolButton* m_hoveredButton = nullptr;

    QList<SidebarAppItem> m_items;
    QList<QToolButton*> m_buttons;

    QList<PinnedAppItem> m_pinnedApps;
    QList<QToolButton*> m_pinnedButtons;
    QSet<QString> m_runningPinnedIds;
    QSet<QString> m_lockedContainers;
    QString m_activeContainerId = QStringLiteral("default");
    bool m_globalDnd = false;
    QPoint m_dragStartPos;
};
