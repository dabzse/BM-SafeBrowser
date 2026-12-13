#pragma once

#include "AppSettings.h"

#include <QDateTime>
#include <QList>
#include <QMainWindow>
#include <QMap>
#include <QPixmap>
#include <QUrl>

class AppSidebar;
class ProfileManager;
class RightQuickDock;
class SidePanelWidget;
class QCloseEvent;
class QCompleter;
class QHBoxLayout;
class QLineEdit;
class QListWidget;
class QMenu;
class QSplitter;
class QTabBar;
class QStackedWidget;
class QTimer;
class QToolButton;
class QWebEnginePage;
class QWebEngineView;
class QWidget;
struct PinnedAppItem;
struct SidebarAppItem;

/**
 * @brief Main browser window combining Sidekick/Wavebox sidebar, isolated container
 *        workspaces, Zen button tabs, Sleeping Tabs, Compact Mode, Split View,
 *        and a collapsible right panel.
 */
class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override = default;

protected:
    void closeEvent(QCloseEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

public slots:
    void openNewTab(const QUrl& url, const QString& containerId, const QString& appId = QString());
    void openPrivateTab();
    void navigateCurrentTab(const QString& inputText);
    void toggleSplitView();
    void toggleRightPanel();
    void toggleCompactMode();
    void toggleVerticalTabs();
    void toggleFocusMode();
    void toggleLeftSidebar();
    void toggleMenuBar();
    void toggleBookmarksBar();
    void toggleFindBar();
    void toggleTheme();
    void toggleReaderMode();
    void toggleDevTools();
    void inspectElement();
    void toggleFullScreen();
    void viewPageSource();
    void toggleMuteCurrentTab();
    void reopenLastClosedTab();
    void openCommandPalette();
    void openTabSearchPopup();
    void openUrlInSplitView(const QUrl& url, const QString& containerId);
    void closeDuplicateTabs();
    void sortTabsByDomain();
    void sleepContainerTabs(const QString& containerId);
    void toggleBookmarkCurrentPage();
    void onAddBookmarkFolderRequested();
    void captureCurrentPage();
    void clearBrowsingData();
    void printCurrentPage();
    void savePageAs();
    void bookmarkAllTabs();
    void renameWindow();
    void openTaskManager();
    void showShareQrDialog();
    void importBookmarksFromBrowser();
    void onAddUserProfileRequested();
    void onEditActiveUserProfileRequested();
    void switchUserProfile(const QString& profileId);

private slots:
    void onTabChanged(int tabBarIndex);
    void onTabCloseRequested(int tabBarIndex);
    void onAppActivated(const SidebarAppItem& item);
    void onAddAppRequested();
    void onAddPinnedAppRequested(const QString& containerId);
    void onAddQuickAppRequested();
    void onSettingsRequested();
    void onExtensionsRequested();
    void onPasswordManagerRequested();
    void sleepInactiveTabs();

private:
    struct TabEntry {
        QWebEngineView* view = nullptr;
        QString containerId;
        QString appId;
        QString title;
        QDateTime lastActiveUtc;
        bool isSleeping = false;
        bool isPinned = false;
        bool isMuted = false;
        QPixmap thumbnail;
        quint64 savedMemoryMb = 0;
    };

    struct ClosedTabEntry {
        QUrl url;
        QString containerId;
        QString appId;
    };

    struct DownloadEntry {
        QString fileName;
        QString filePath;
        qint64 receivedBytes = 0;
        qint64 totalBytes = 0;
        bool finished = false;
        bool failed = false;
    };

    void setupUi();
    void setupMenuBar();
    void buildProfileMenu(QMenu* menu);
    void updateProfileButtonVisual();
    void buildThreeDotMenu(QMenu* menu);
    void buildDownloadsMenu(QMenu* menu);
    void showTabContextMenu(int barIdx, const QPoint& globalPos);
    void setupApps();
    bool restoreSession();
    void saveSession() const;
    void refreshBookmarksMenu();
    void rebuildBookmarksBar();
    void refreshUrlCompleter();
    void applyBlankWallpaper(QWebEngineView* view);
    void attachWebContextMenu(QWebEngineView* view);
    QString resolveWallpaperFile() const;
    void rebuildTabBarForContainer(const QString& containerId, QWebEngineView* focusView = nullptr);
    void sleepTabAt(int globalIndex);
    void wakeTab(int globalIndex);
    void captureTabThumbnail(int globalIndex);
    void syncSidebarState();
    void updateContainerPillVisual();
    bool ensureContainerUnlocked(const QString& containerId);
    void showContainerPreview(const QString& containerId, const QPoint& anchorGlobal);
    void showPinnedAppPreview(const QString& pinnedId, const QPoint& anchorGlobal);
    void handleInternalUrl(const QUrl& url);
    static quint64 readRendererMemoryMb(QWebEnginePage* page);
    static QString formatRelativeAge(const QDateTime& utcTime);
    QString formatTabLabel(const TabEntry& entry) const;
    QWebEngineView* currentWebView() const;
    QUrl normalizeUrl(const QString& rawInput) const;
    QString extractUnreadBadge(const QString& title) const;

    ProfileManager* m_profileManager = nullptr;
    AppSidebar* m_sidebar = nullptr;
    RightQuickDock* m_rightQuickDock = nullptr;

    QWidget* m_tabRowWidget = nullptr;
    QToolButton* m_tabActionsButton = nullptr;
    QToolButton* m_containerPillButton = nullptr;
    QWidget* m_navRowWidget = nullptr;
    QWidget* m_bookmarksBarWidget = nullptr;
    QHBoxLayout* m_bookmarksBarLayout = nullptr;
    QTabBar* m_tabBar = nullptr;
    QLineEdit* m_urlBar = nullptr;
    QCompleter* m_urlCompleter = nullptr;
    QMenu* m_bookmarksMenu = nullptr;
    QToolButton* m_shieldButton = nullptr;
    QToolButton* m_sidebarMenuButton = nullptr;
    QToolButton* m_bookmarkStarButton = nullptr;
    QToolButton* m_extensionsButton = nullptr;
    QToolButton* m_downloadsButton = nullptr;
    QToolButton* m_profileButton = nullptr;
    QToolButton* m_splitButton = nullptr;
    QToolButton* m_captureButton = nullptr;
    QToolButton* m_readerButton = nullptr;
    QToolButton* m_panelButton = nullptr;
    QToolButton* m_globalSearchButton = nullptr;
    QToolButton* m_hamburgerButton = nullptr;

    QListWidget* m_verticalTabsList = nullptr;

    QSplitter* m_contentSplitter = nullptr;
    QStackedWidget* m_tabStack = nullptr;
    QWebEngineView* m_splitView = nullptr;
    QWebEngineView* m_devToolsView = nullptr;
    SidePanelWidget* m_rightPanel = nullptr;

    QWidget* m_findBar = nullptr;
    QLineEdit* m_findEdit = nullptr;

    AppSettings m_settings;
    QTimer* m_sleepTimer = nullptr;
    QTimer* m_sessionSaveTimer = nullptr;
    int m_sleepTimeoutMinutes = 15;
    quint64 m_savedMemoryMb = 0;
    bool m_compactMode = false;
    bool m_focusMode = false;
    bool m_globalDnd = false;
    bool m_verticalTabsMode = false;

    QMap<QString, QString> m_lockedContainerPins;
    QList<TabEntry> m_tabs;
    QList<ClosedTabEntry> m_closedTabs;
    QList<DownloadEntry> m_downloads;
    QList<int> m_visibleTabIndices;
    QString m_activeContainerId = QStringLiteral("default");
    QString m_activeAppId = QStringLiteral("ws_default");
};
