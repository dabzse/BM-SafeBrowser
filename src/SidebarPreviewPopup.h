#pragma once

#include "AppSidebar.h"

#include <QDialog>
#include <QIcon>
#include <QList>
#include <QPair>
#include <QPixmap>
#include <QString>
#include <QUrl>

struct PreviewTabCard {
    int globalIndex = -1;
    QString title;
    QIcon icon;
    QPixmap thumbnail;
    bool isSleeping = false;
};

struct ContainerPreviewData {
    QString containerId;
    QString title;
    bool allMuted = false;
    QList<PreviewTabCard> tabs;
    QList<PinnedAppItem> pinnedApps;
};

struct PinnedAppPreviewData {
    PinnedAppItem app;
    bool isRunning = false;
    bool isMuted = false;
    QList<QPair<QString, QUrl>> recentUrls;
    QList<SidebarAppItem> containers;
};

/**
 * @brief Floating Wavebox Container Preview Card & Sidekick Pinned App Drawer.
 */
class SidebarPreviewPopup : public QDialog {
    Q_OBJECT

public:
    explicit SidebarPreviewPopup(QWidget* parent = nullptr);

    void showForContainer(const ContainerPreviewData& data, const QPoint& anchorRightTop);
    void showForPinnedApp(const PinnedAppPreviewData& data, const QPoint& anchorRightTop);

signals:
    void focusTabRequested(int globalIndex);
    void sleepContainerRequested(const QString& containerId);
    void toggleMuteContainerRequested(const QString& containerId);
    void editContainerRequested(const QString& containerId);
    void newTabInContainerRequested(const QString& containerId);
    void pinCurrentPageToContainerRequested(const QString& containerId);
    void pinnedAppActivated(const PinnedAppItem& app);

    void toggleMutePinnedAppRequested(const PinnedAppItem& app);
    void openPinnedAppInContainerRequested(const PinnedAppItem& app, const QString& containerId);
    void openRecentUrlRequested(const QUrl& url, const QString& containerId);
    void closePinnedAppTabsRequested(const PinnedAppItem& app);
    void removePinnedAppRequested(const QString& pinnedId);

private:
    void clearContent();
    void positionAtAnchor(const QPoint& anchorRightTop);
};
