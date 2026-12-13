#include "MainWindow.h"

#include "AppConfigStore.h"
#include "AppSidebar.h"
#include "BookmarkStore.h"
#include "CommandPaletteDialog.h"
#include "ExtensionsDialog.h"
#include "I18n.h"
#include "PasswordManagerDialog.h"
#include "PortablePaths.h"
#include "ProfileManager.h"
#include "RightQuickDock.h"
#include "ShieldInterceptor.h"
#include "SidebarPreviewPopup.h"
#include "SidePanelWidget.h"
#include "TabSearchPopup.h"
#include "Theme.h"

#include <QApplication>
#include <algorithm>
#include <functional>

#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QComboBox>
#include <QCompleter>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QSet>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QSplitter>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStringListModel>
#include <QTabBar>
#include <QTimer>
#include <QToolButton>
#include <QUuid>
#include <QVBoxLayout>
#include <QWebEngineContextMenuRequest>
#include <QWebEngineDownloadRequest>
#include <QWebEnginePage>
#include <QWebEngineProfile>
#include <QWebEngineScript>
#include <QWebEngineScriptCollection>
#include <QWebEngineSettings>
#include <QWebEngineView>
#include <QWidgetAction>

#ifdef Q_OS_LINUX
#include <unistd.h>
#endif

namespace {

class BmWebPage : public QWebEnginePage {
public:
    using ActionHandler = std::function<void(const QUrl&)>;

    BmWebPage(QWebEngineProfile* profile, ActionHandler handler, QObject* parent = nullptr)
        : QWebEnginePage(profile, parent)
        , m_handler(std::move(handler))
    {
    }

protected:
    bool acceptNavigationRequest(const QUrl& url, NavigationType type, bool isMainFrame) override
    {
        Q_UNUSED(type);
        if (isMainFrame && url.scheme() == QLatin1String("bmsb")) {
            if (m_handler) {
                m_handler(url);
            }
            return false;
        }
        return QWebEnginePage::acceptNavigationRequest(url, type, isMainFrame);
    }

private:
    ActionHandler m_handler;
};

} // namespace

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent)
    , m_profileManager(new ProfileManager(this))
{
    setWindowTitle(QStringLiteral("BM::SafeBrowser()"));
    resize(1360, 860);

    m_settings = AppSettings::load();
    I18n::setLanguage(m_settings.language);
    m_profileManager->setActiveUserProfile(m_settings.activeProfileId);
    m_sleepTimeoutMinutes = m_settings.sleepTimeoutMinutes;
    m_profileManager->shield()->setEnabled(m_settings.shieldEnabled);

    setupUi();
    updateProfileButtonVisual();
    setupMenuBar();
    menuBar()->setVisible(m_settings.showMenuBar);
    setupApps();
    refreshUrlCompleter();

    qApp->installEventFilter(this);

    m_sleepTimer = new QTimer(this);
    m_sleepTimer->setInterval(60 * 1000);
    connect(m_sleepTimer, &QTimer::timeout, this, &MainWindow::sleepInactiveTabs);
    m_sleepTimer->start();

    m_sessionSaveTimer = new QTimer(this);
    m_sessionSaveTimer->setInterval(30 * 1000);
    connect(m_sessionSaveTimer, &QTimer::timeout, this, &MainWindow::saveSession);
    m_sessionSaveTimer->start();

    // Mute shortcut (not on menuBar, so no ambiguity)
    auto* muteShortcut = new QShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+M")), this);
    muteShortcut->setContext(Qt::ApplicationShortcut);
    connect(muteShortcut, &QShortcut::activated, this, &MainWindow::toggleMuteCurrentTab);

    connect(m_profileManager, &ProfileManager::downloadRequested, this, [this](QWebEngineDownloadRequest* req) {
        const QString fileName = req->downloadFileName();
        const QString filePath = QDir(PortablePaths::downloadsDir()).filePath(fileName);
        m_downloads.prepend({fileName, filePath, req->receivedBytes(), req->totalBytes(), false, false});
        const int idx = 0;

        if (m_downloadsButton) {
            m_downloadsButton->setText(QStringLiteral("⬇ %1").arg(m_downloads.size()));
        }
        statusBar()->showMessage(I18n::tr("Letöltés indult: %1 → downloads/", "Download started: %1 → downloads/").arg(fileName), 4000);

        connect(req, &QWebEngineDownloadRequest::receivedBytesChanged, this, [this, req, filePath]() {
            for (DownloadEntry& d : m_downloads) {
                if (d.filePath == filePath && !d.finished) {
                    d.receivedBytes = req->receivedBytes();
                    d.totalBytes = req->totalBytes();
                    break;
                }
            }
        });
        connect(req, &QWebEngineDownloadRequest::isFinishedChanged, this, [this, req, fileName, filePath]() {
            if (req->isFinished()) {
                for (DownloadEntry& d : m_downloads) {
                    if (d.filePath == filePath && !d.finished) {
                        d.receivedBytes = req->receivedBytes();
                        d.totalBytes = req->totalBytes();
                        d.finished = true;
                        d.failed = (req->state() == QWebEngineDownloadRequest::DownloadInterrupted);
                        break;
                    }
                }
                statusBar()->showMessage(I18n::tr("Letöltés kész: %1", "Download finished: %1").arg(fileName), 5000);
            }
        });
        Q_UNUSED(idx);
    });
}

void MainWindow::setupUi()
{
    auto* central = new QWidget(this);
    auto* rootLayout = new QHBoxLayout(central);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    // 1. Left Sidekick / Wavebox Sidebar
    m_sidebar = new AppSidebar(central);
    connect(m_sidebar, &AppSidebar::appActivated, this, &MainWindow::onAppActivated);
    connect(m_sidebar, &AppSidebar::newTabInAppRequested, this, [this](const SidebarAppItem& item) {
        m_activeContainerId = item.containerId;
        m_activeAppId = item.id;
        m_sidebar->setActiveApp(item.id);
        openNewTab(item.url, item.containerId, item.id);
    });
    connect(m_sidebar, &AppSidebar::appRenamed, this, [this](const QString&, const QString&, const QString&) {
        AppConfigStore::saveApps(m_sidebar->items());
    });
    connect(m_sidebar, &AppSidebar::appEnabledChanged, this, [this](const QString&, bool) {
        AppConfigStore::saveApps(m_sidebar->items());
    });
    connect(m_sidebar, &AppSidebar::appMosaicChanged, this, [this](const QString&, bool) {
        AppConfigStore::saveApps(m_sidebar->items());
    });
    connect(m_sidebar, &AppSidebar::appRemoved, this, [this](const QString&) {
        AppConfigStore::saveApps(m_sidebar->items());
    });
    connect(m_sidebar, &AppSidebar::containerPreviewRequested, this, &MainWindow::showContainerPreview);
    connect(m_sidebar, &AppSidebar::pinnedAppPreviewRequested, this, &MainWindow::showPinnedAppPreview);
    connect(m_sidebar, &AppSidebar::addAppRequested, this, &MainWindow::onAddAppRequested);
    connect(m_sidebar, &AppSidebar::pinnedAppActivated, this, [this](const PinnedAppItem& app) {
        if (!ensureContainerUnlocked(app.containerId)) {
            return;
        }
        openNewTab(app.url, app.containerId, m_activeAppId);
        if (auto* view = currentWebView(); view && !app.icon.endsWith(QStringLiteral(".png"))) {
            connect(view, &QWebEngineView::iconChanged, this, [this, appId = app.id](const QIcon& icon) {
                if (icon.isNull()) return;
                PortablePaths::ensureDirectories();
                const QString fileName = QStringLiteral("%1.png").arg(appId);
                const QString fullPath = QDir(PortablePaths::faviconsDir()).filePath(fileName);
                if (icon.pixmap(32, 32).save(fullPath, "PNG")) {
                    m_sidebar->updatePinnedAppIcon(appId, fileName);
                    AppConfigStore::savePinnedApps(m_sidebar->pinnedApps());
                }
            }, Qt::SingleShotConnection);
        }
    });
    connect(m_sidebar, &AppSidebar::pinnedAppSplitRequested, this, [this](const PinnedAppItem& app) {
        if (!ensureContainerUnlocked(app.containerId)) {
            return;
        }
        openUrlInSplitView(app.url, app.containerId);
    });
    connect(m_sidebar, &AppSidebar::addPinnedAppRequested, this, &MainWindow::onAddPinnedAppRequested);
    connect(m_sidebar, &AppSidebar::pinnedAppRemoved, this, [this](const QString&) {
        AppConfigStore::savePinnedApps(m_sidebar->pinnedApps());
    });
    connect(m_sidebar, &AppSidebar::pinnedAppsReordered, this, [this]() {
        AppConfigStore::savePinnedApps(m_sidebar->pinnedApps());
    });
    connect(m_sidebar, &AppSidebar::globalDndToggled, this, [this](bool enabled) {
        m_globalDnd = enabled;
        for (TabEntry& t : m_tabs) {
            if (t.view && t.view->page()) {
                t.view->page()->setAudioMuted(enabled || t.isMuted);
            }
        }
        if (enabled) {
            for (const SidebarAppItem& s : m_sidebar->items()) {
                m_sidebar->setUnreadBadge(s.id, QString());
            }
        }
        statusBar()->showMessage(enabled
            ? I18n::tr("Ne zavarjanak mód aktív (értesítések és hang némítva).", "Do Not Disturb active (notifications & audio muted).")
            : I18n::tr("Ne zavarjanak mód kikapcsolva.", "Do Not Disturb disabled."), 3000);
    });
    connect(m_sidebar, &AppSidebar::containerLockToggled, this, [this](const QString& containerId) {
        if (m_lockedContainerPins.contains(containerId)) {
            if (ensureContainerUnlocked(containerId)) {
                m_lockedContainerPins.remove(containerId);
                QSet<QString> locked;
                for (auto it = m_lockedContainerPins.cbegin(); it != m_lockedContainerPins.cend(); ++it) {
                    locked.insert(it.key());
                }
                m_sidebar->setLockedContainers(locked);
                statusBar()->showMessage(I18n::tr("Konténer feloldva: %1", "Container unlocked: %1").arg(containerId), 3000);
            }
            return;
        }
        bool ok = false;
        const QString pin = QInputDialog::getText(
            this,
            I18n::tr("Konténer zárolása", "Lock Container"),
            I18n::tr("Adj meg egy jelszót / PIN-t a(z) '%1' konténerhez:", "Enter a password / PIN for '%1':").arg(containerId),
            QLineEdit::Password,
            QString(),
            &ok
        );
        if (!ok || pin.isEmpty()) {
            return;
        }
        m_lockedContainerPins.insert(containerId, pin);
        QSet<QString> locked;
        for (auto it = m_lockedContainerPins.cbegin(); it != m_lockedContainerPins.cend(); ++it) {
            locked.insert(it.key());
        }
        m_sidebar->setLockedContainers(locked);
        if (m_activeContainerId == containerId && containerId != QLatin1String("default")) {
            for (const SidebarAppItem& s : m_sidebar->items()) {
                if (s.containerId == QLatin1String("default")) {
                    onAppActivated(s);
                    break;
                }
            }
        }
        statusBar()->showMessage(I18n::tr("Konténer zárolva: %1", "Container locked: %1").arg(containerId), 3000);
    });
    connect(m_sidebar, &AppSidebar::compactModeRequested, this, &MainWindow::toggleCompactMode);
    connect(m_sidebar, &AppSidebar::settingsRequested, this, &MainWindow::onSettingsRequested);
    rootLayout->addWidget(m_sidebar);

    // 1b. Optional Edge-style Vertical Tabs Pane (hidden by default)
    m_verticalTabsList = new QListWidget(central);
    m_verticalTabsList->setFixedWidth(210);
    m_verticalTabsList->setContextMenuPolicy(Qt::CustomContextMenu);
    m_verticalTabsList->hide();
    connect(m_verticalTabsList, &QListWidget::currentRowChanged, this, &MainWindow::onTabChanged);
    connect(m_verticalTabsList, &QListWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        const int row = m_verticalTabsList->row(m_verticalTabsList->itemAt(pos));
        if (row >= 0) {
            showTabContextMenu(row, m_verticalTabsList->mapToGlobal(pos));
        }
    });
    rootLayout->addWidget(m_verticalTabsList);

    // 2. Main Browser Column (Tabs + NavBar + Content Splitter)
    auto* browserColumn = new QWidget(central);
    auto* colLayout = new QVBoxLayout(browserColumn);
    colLayout->setContentsMargins(6, 6, 6, 6);
    colLayout->setSpacing(6);

    // 2a. Zen + Wavebox + Edge + Brave Button Tab Strip (filtered per active container)
    m_tabRowWidget = new QWidget(browserColumn);
    auto* tabRow = new QHBoxLayout(m_tabRowWidget);
    tabRow->setContentsMargins(0, 0, 0, 0);
    tabRow->setSpacing(6);

    m_tabActionsButton = new QToolButton(m_tabRowWidget);
    m_tabActionsButton->setObjectName(QStringLiteral("TabActionsButton"));
    m_tabActionsButton->setText(QStringLiteral("⌄"));
    m_tabActionsButton->setToolTip(I18n::tr("Lapműveletek és Lapkereső (Ctrl+Shift+A)", "Tab Actions & Search (Ctrl+Shift+A)"));
    m_tabActionsButton->setFixedSize(30, 30);
    connect(m_tabActionsButton, &QToolButton::clicked, this, &MainWindow::openTabSearchPopup);

    m_containerPillButton = new QToolButton(m_tabRowWidget);
    m_containerPillButton->setObjectName(QStringLiteral("ContainerPill"));
    m_containerPillButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_containerPillButton->setIconSize(QSize(15, 15));
    m_containerPillButton->setToolTip(I18n::tr("Aktív konténer gyors előnézete", "Active container preview"));
    connect(m_containerPillButton, &QToolButton::clicked, this, [this]() {
        showContainerPreview(m_activeContainerId,
            m_containerPillButton->mapToGlobal(QPoint(0, m_containerPillButton->height() + 4)));
    });

    m_tabBar = new QTabBar(m_tabRowWidget);
    m_tabBar->setObjectName(QStringLiteral("ZenTabBar"));
    m_tabBar->setExpanding(false);
    m_tabBar->setMovable(false);
    m_tabBar->setTabsClosable(true);
    m_tabBar->setIconSize(QSize(16, 16));
    m_tabBar->setContextMenuPolicy(Qt::CustomContextMenu);
    m_tabBar->installEventFilter(this);
    connect(m_tabBar, &QTabBar::currentChanged, this, &MainWindow::onTabChanged);
    connect(m_tabBar, &QTabBar::tabCloseRequested, this, &MainWindow::onTabCloseRequested);
    connect(m_tabBar, &QTabBar::customContextMenuRequested, this, [this](const QPoint& pos) {
        const int barIdx = m_tabBar->tabAt(pos);
        if (barIdx >= 0) {
            showTabContextMenu(barIdx, m_tabBar->mapToGlobal(pos));
        }
    });

    auto* newTabBtn = new QToolButton(m_tabRowWidget);
    newTabBtn->setObjectName(QStringLiteral("NewTabButton"));
    newTabBtn->setText(QStringLiteral("+"));
    newTabBtn->setToolTip(I18n::tr("Új fül az aktuális konténerben", "New tab in current container"));
    connect(newTabBtn, &QToolButton::clicked, this, [this]() {
        openNewTab(QUrl(m_settings.homepage), m_activeContainerId, m_activeAppId);
    });

    tabRow->addWidget(m_tabActionsButton);
    tabRow->addWidget(m_containerPillButton);
    tabRow->addWidget(m_tabBar, 1);
    tabRow->addWidget(newTabBtn);
    colLayout->addWidget(m_tabRowWidget);

    // 2b. Navigation & Tools Bar
    m_navRowWidget = new QWidget(browserColumn);
    auto* navRow = new QHBoxLayout(m_navRowWidget);
    navRow->setContentsMargins(0, 0, 0, 0);
    navRow->setSpacing(6);

    auto makeNavBtn = [this](const QString& text, const QString& tip) {
        auto* btn = new QToolButton(m_navRowWidget);
        btn->setObjectName(QStringLiteral("NavButton"));
        btn->setText(text);
        btn->setToolTip(tip);
        btn->setFixedSize(32, 32);
        return btn;
    };

    auto* backBtn = makeNavBtn(QStringLiteral("←"), I18n::tr("Vissza", "Back"));
    auto* fwdBtn = makeNavBtn(QStringLiteral("→"), I18n::tr("Előre", "Forward"));
    auto* reloadBtn = makeNavBtn(QStringLiteral("↻"), I18n::tr("Frissítés", "Reload"));

    m_sidebarMenuButton = makeNavBtn(QStringLiteral("◧"), I18n::tr("Oldalsáv és fülek elrendezése", "Sidebar & Tabs Layout"));
    m_sidebarMenuButton->setPopupMode(QToolButton::InstantPopup);
    auto* sidebarLayoutMenu = new QMenu(m_sidebarMenuButton);
    sidebarLayoutMenu->addAction(I18n::tr("Függőleges fülek", "Vertical Tabs"), this, &MainWindow::toggleVerticalTabs);
    sidebarLayoutMenu->addAction(I18n::tr("Oldalsáv elrejtése / mutatása", "Hide / Show Sidebar"), this, &MainWindow::toggleLeftSidebar);
    m_sidebarMenuButton->setMenu(sidebarLayoutMenu);

    connect(backBtn, &QToolButton::clicked, this, [this]() {
        if (auto* view = currentWebView()) view->back();
    });
    connect(fwdBtn, &QToolButton::clicked, this, [this]() {
        if (auto* view = currentWebView()) view->forward();
    });
    connect(reloadBtn, &QToolButton::clicked, this, [this]() {
        if (auto* view = currentWebView()) view->reload();
    });

    m_urlBar = new QLineEdit(browserColumn);
    m_urlBar->setObjectName(QStringLiteral("UrlBar"));
    m_urlBar->setPlaceholderText(I18n::tr("Keress vagy írj be egy URL-t...", "Search or enter URL..."));
    m_urlCompleter = new QCompleter(this);
    m_urlCompleter->setCaseSensitivity(Qt::CaseInsensitive);
    m_urlCompleter->setFilterMode(Qt::MatchContains);
    m_urlBar->setCompleter(m_urlCompleter);
    connect(m_urlBar, &QLineEdit::returnPressed, this, [this]() {
        navigateCurrentTab(m_urlBar->text());
    });

    m_bookmarkStarButton = makeNavBtn(QStringLiteral("★"), I18n::tr("Könyvjelző mentése / törlése (Ctrl+D)", "Bookmark / Unbookmark (Ctrl+D)"));
    connect(m_bookmarkStarButton, &QToolButton::clicked, this, &MainWindow::toggleBookmarkCurrentPage);

    m_shieldButton = makeNavBtn(QStringLiteral("🛡"), I18n::tr("Brave-stílusú védelem", "Brave-style Shields"));
    m_shieldButton->setCheckable(true);
    m_shieldButton->setChecked(m_settings.shieldEnabled);
    m_shieldButton->setMinimumWidth(52);
    connect(m_shieldButton, &QToolButton::toggled, this, [this](bool checked) {
        auto* shield = m_profileManager->shield();
        shield->setEnabled(checked);
        const quint64 count = shield->blockedCount();
        m_shieldButton->setToolTip(checked
            ? QStringLiteral("Brave-stílusú védelem: aktív (%1 blokkolt kérés)").arg(count)
            : QStringLiteral("Brave-stílusú védelem: kikapcsolva"));
        m_rightPanel->setShieldStatus(checked, count);
    });
    connect(m_profileManager->shield(), &ShieldInterceptor::requestBlocked, this,
        [this](const QUrl&, const QUrl&, quint64 totalBlocked) {
            m_shieldButton->setText(QStringLiteral("🛡 %1").arg(totalBlocked));
            m_shieldButton->setToolTip(
                QStringLiteral("Brave-stílusú védelem: aktív (%1 blokkolt kérés)").arg(totalBlocked));
            m_rightPanel->setShieldStatus(m_profileManager->shield()->isEnabled(), totalBlocked);
        }, Qt::QueuedConnection);

    m_extensionsButton = makeNavBtn(QStringLiteral("🧩"), I18n::tr("Bővítmények és Kiegészítők", "Extensions & Plugins"));
    connect(m_extensionsButton, &QToolButton::clicked, this, &MainWindow::onExtensionsRequested);

    m_downloadsButton = makeNavBtn(QStringLiteral("⬇"), I18n::tr("Letöltések (Ctrl+J)", "Downloads (Ctrl+J)"));
    m_downloadsButton->setPopupMode(QToolButton::InstantPopup);
    m_downloadsButton->setMinimumWidth(36);
    auto* dlMenu = new QMenu(m_downloadsButton);
    connect(dlMenu, &QMenu::aboutToShow, this, [this, dlMenu]() {
        buildDownloadsMenu(dlMenu);
    });
    m_downloadsButton->setMenu(dlMenu);

    m_splitButton = makeNavBtn(QStringLiteral("◫"), I18n::tr("Osztott nézet", "Split View"));
    m_splitButton->setCheckable(true);
    connect(m_splitButton, &QToolButton::clicked, this, &MainWindow::toggleSplitView);

    m_captureButton = makeNavBtn(QStringLiteral("📸"), I18n::tr("Képernyőmentés (Ctrl+Shift+S)", "Web Capture (Ctrl+Shift+S)"));
    connect(m_captureButton, &QToolButton::clicked, this, &MainWindow::captureCurrentPage);

    m_readerButton = makeNavBtn(QStringLiteral("📖"), I18n::tr("Olvasómód", "Reader Mode"));
    m_readerButton->setCheckable(true);
    connect(m_readerButton, &QToolButton::clicked, this, &MainWindow::toggleReaderMode);

    m_panelButton = makeNavBtn(QStringLiteral("💬"), I18n::tr("Oldalsó panel", "Side Panel"));
    m_panelButton->setCheckable(true);
    connect(m_panelButton, &QToolButton::clicked, this, &MainWindow::toggleRightPanel);

    m_globalSearchButton = makeNavBtn(QStringLiteral("🔍"), I18n::tr("Globális kereső (Ctrl+K / Alt+S)", "Global Search (Ctrl+K / Alt+S)"));
    connect(m_globalSearchButton, &QToolButton::clicked, this, &MainWindow::openCommandPalette);

    m_profileButton = makeNavBtn(QStringLiteral("👤"), I18n::tr("Profil és Munkaterületek", "Profile & Workspaces"));
    m_profileButton->setPopupMode(QToolButton::InstantPopup);
    auto* profileMenu = new QMenu(m_profileButton);
    connect(profileMenu, &QMenu::aboutToShow, this, [this, profileMenu]() {
        buildProfileMenu(profileMenu);
    });
    m_profileButton->setMenu(profileMenu);

    m_hamburgerButton = makeNavBtn(QStringLiteral("⋮"), I18n::tr("Főmenü", "Main Menu"));
    m_hamburgerButton->setPopupMode(QToolButton::InstantPopup);
    auto* burgerMenu = new QMenu(m_hamburgerButton);
    connect(burgerMenu, &QMenu::aboutToShow, this, [this, burgerMenu]() {
        buildThreeDotMenu(burgerMenu);
    });
    m_hamburgerButton->setMenu(burgerMenu);

    navRow->addWidget(m_sidebarMenuButton);
    navRow->addWidget(backBtn);
    navRow->addWidget(fwdBtn);
    navRow->addWidget(reloadBtn);
    navRow->addWidget(m_urlBar, 1);
    navRow->addWidget(m_bookmarkStarButton);
    navRow->addWidget(m_shieldButton);
    navRow->addWidget(m_extensionsButton);
    navRow->addWidget(m_downloadsButton);
    navRow->addWidget(m_splitButton);
    navRow->addWidget(m_captureButton);
    navRow->addWidget(m_readerButton);
    navRow->addWidget(m_panelButton);
    navRow->addWidget(m_globalSearchButton);
    navRow->addWidget(m_profileButton);
    navRow->addWidget(m_hamburgerButton);
    colLayout->addWidget(m_navRowWidget);

    // 2b2. Bookmarks Bar (folders + root bookmarks + quick add)
    m_bookmarksBarWidget = new QWidget(browserColumn);
    m_bookmarksBarLayout = new QHBoxLayout(m_bookmarksBarWidget);
    m_bookmarksBarLayout->setContentsMargins(2, 0, 2, 0);
    m_bookmarksBarLayout->setSpacing(6);
    m_bookmarksBarWidget->setVisible(m_settings.showBookmarksBar);
    colLayout->addWidget(m_bookmarksBarWidget);
    rebuildBookmarksBar();

    // 2c. Central Splitter (Main Web Stack + Optional Split View + Right Panel)
    m_contentSplitter = new QSplitter(Qt::Horizontal, browserColumn);
    m_tabStack = new QStackedWidget(m_contentSplitter);
    m_contentSplitter->addWidget(m_tabStack);

    // Secondary Split View (hidden by default)
    m_splitView = new QWebEngineView(m_contentSplitter);
    m_splitView->setPage(new QWebEnginePage(m_profileManager->profileForContainer(m_activeContainerId), m_splitView));
    m_splitView->setUrl(QUrl(m_settings.homepage));
    m_splitView->hide();
    m_contentSplitter->addWidget(m_splitView);

    // Right Collapsible Panel (Dissenter comment layer + Brave/uMatrix tools)
    m_rightPanel = new SidePanelWidget(m_contentSplitter);
    connect(m_rightPanel, &SidePanelWidget::sleepInactiveTabsRequested, this, [this]() {
        const int savedTimeout = m_sleepTimeoutMinutes;
        m_sleepTimeoutMinutes = 0;
        sleepInactiveTabs();
        m_sleepTimeoutMinutes = savedTimeout;
    });
    connect(m_rightPanel, &SidePanelWidget::httpsOnlyToggled, this, [this](bool enabled) {
        m_profileManager->shield()->setHttpsOnly(enabled);
    });
    connect(m_rightPanel, &SidePanelWidget::siteThirdPartyScriptsToggled, this, [this](const QString& siteHost, bool block) {
        m_profileManager->shield()->setSiteBlockThirdPartyScripts(siteHost, block);
        if (auto* view = currentWebView()) {
            view->reload();
        }
    });
    connect(m_rightPanel, &SidePanelWidget::siteDomainOverrideRequested, this, [this](const QString& siteHost, const QString& targetHost, bool allow) {
        m_profileManager->shield()->setSiteDomainOverride(siteHost, targetHost, allow);
        if (auto* view = currentWebView()) {
            view->reload();
        }
    });
    connect(m_profileManager->shield(), &ShieldInterceptor::requestBlockedDetail,
        m_rightPanel, &SidePanelWidget::recordBlockedRequest, Qt::QueuedConnection);
    connect(m_rightPanel, &SidePanelWidget::openUrlRequested, this, [this](const QUrl& url) {
        openNewTab(url, m_activeContainerId, m_activeAppId);
    });
    m_rightPanel->hide();
    m_contentSplitter->addWidget(m_rightPanel);

    m_devToolsView = new QWebEngineView(m_contentSplitter);
    m_devToolsView->setMinimumWidth(340);
    m_devToolsView->page()->setBackgroundColor(Theme::isLight(m_settings.theme) ? QColor(QStringLiteral("#ffffff")) : QColor(QStringLiteral("#1e1e1e")));
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
    m_devToolsView->page()->settings()->setAttribute(QWebEngineSettings::ForceDarkMode, !Theme::isLight(m_settings.theme));
#endif
    connect(m_devToolsView->page(), &QWebEnginePage::windowCloseRequested, this, [this]() {
        if (auto* view = currentWebView(); view && view->page()) {
            view->page()->setDevToolsPage(nullptr);
        }
        m_devToolsView->hide();
    });
    connect(m_devToolsView, &QWebEngineView::loadFinished, this, [this](bool ok) {
        if (!ok) {
            return;
        }
        const bool isDark = !Theme::isLight(m_settings.theme);
        if (isDark) {
            m_devToolsView->page()->runJavaScript(QStringLiteral(
                "try {"
                "  localStorage.setItem('uiTheme', '\"dark\"');"
                "  document.documentElement.style.colorScheme = 'dark';"
                "  document.documentElement.classList.add('theme-with-dark-background', '-theme-with-dark-background');"
                "  if (document.body) { document.body.style.backgroundColor = '#202124'; document.body.style.color = '#e8eaed'; }"
                "} catch(e) {}"
            ));
        } else {
            m_devToolsView->page()->runJavaScript(QStringLiteral(
                "try {"
                "  localStorage.setItem('uiTheme', '\"default\"');"
                "  document.documentElement.style.colorScheme = 'light';"
                "  document.documentElement.classList.remove('theme-with-dark-background', '-theme-with-dark-background');"
                "} catch(e) {}"
            ));
        }
    });

    // Ensure DevTools boots directly into dark theme before its JS initializes
    QWebEngineScript devToolsDarkScript;
    devToolsDarkScript.setName(QStringLiteral("bm_devtools_dark"));
    devToolsDarkScript.setInjectionPoint(QWebEngineScript::DocumentCreation);
    devToolsDarkScript.setWorldId(QWebEngineScript::MainWorld);
    devToolsDarkScript.setSourceCode(QStringLiteral(
        "try {"
        "  localStorage.setItem('uiTheme', '\"dark\"');"
        "  const origMatch = window.matchMedia;"
        "  window.matchMedia = function(q) {"
        "    if (q && q.indexOf('prefers-color-scheme: dark') !== -1) {"
        "      return { matches: true, media: q, onchange: null, addListener: function(){}, removeListener: function(){}, addEventListener: function(){}, removeEventListener: function(){}, dispatchEvent: function(){ return false; } };"
        "    }"
        "    return origMatch ? origMatch.call(window, q) : { matches: false, media: q };"
        "  };"
        "} catch(e) {}"
    ));
    if (!Theme::isLight(m_settings.theme)) {
        m_devToolsView->page()->scripts().insert(devToolsDarkScript);
    }
    m_devToolsView->hide();
    m_contentSplitter->addWidget(m_devToolsView);

    colLayout->addWidget(m_contentSplitter, 1);

    // 2d. Ctrl+F Find-in-Page Bar (hidden by default)
    m_findBar = new QWidget(browserColumn);
    auto* findLayout = new QHBoxLayout(m_findBar);
    findLayout->setContentsMargins(4, 2, 4, 2);
    findLayout->setSpacing(6);

    m_findEdit = new QLineEdit(m_findBar);
    m_findEdit->setPlaceholderText(QStringLiteral("Keresés az oldalon (Enter)..."));
    auto* findNextBtn = new QToolButton(m_findBar);
    findNextBtn->setText(QStringLiteral("↓"));
    auto* findPrevBtn = new QToolButton(m_findBar);
    findPrevBtn->setText(QStringLiteral("↑"));
    auto* findCloseBtn = new QToolButton(m_findBar);
    findCloseBtn->setText(QStringLiteral("✕"));

    connect(m_findEdit, &QLineEdit::returnPressed, this, [this]() {
        if (auto* v = currentWebView()) v->findText(m_findEdit->text());
    });
    connect(findNextBtn, &QToolButton::clicked, this, [this]() {
        if (auto* v = currentWebView()) v->findText(m_findEdit->text());
    });
    connect(findPrevBtn, &QToolButton::clicked, this, [this]() {
        if (auto* v = currentWebView()) v->findText(m_findEdit->text(), QWebEnginePage::FindBackward);
    });
    connect(findCloseBtn, &QToolButton::clicked, this, [this]() {
        if (auto* v = currentWebView()) v->findText(QString());
        m_findBar->hide();
    });

    findLayout->addWidget(m_findEdit, 1);
    findLayout->addWidget(findPrevBtn);
    findLayout->addWidget(findNextBtn);
    findLayout->addWidget(findCloseBtn);
    m_findBar->hide();
    colLayout->addWidget(m_findBar);

    rootLayout->addWidget(browserColumn, 1);

    // 3. Right Narrow Brave/Edge Quick Dock (container-independent)
    m_rightQuickDock = new RightQuickDock(central);
    connect(m_rightQuickDock, &RightQuickDock::quickAppActivated, this, [this](const QuickAppItem& app) {
        openNewTab(app.url, m_activeContainerId, m_activeAppId);
    });
    connect(m_rightQuickDock, &RightQuickDock::addQuickAppRequested, this, &MainWindow::onAddQuickAppRequested);
    connect(m_rightQuickDock, &RightQuickDock::quickAppRemoved, this, [this](const QString&) {
        AppConfigStore::saveQuickApps(m_rightQuickDock->quickApps());
    });
    m_rightQuickDock->setDisplayMode(m_settings.rightDockMode);
    rootLayout->addWidget(m_rightQuickDock);

    setCentralWidget(central);
}

void MainWindow::setupApps()
{
    const QList<SidebarAppItem> apps = AppConfigStore::loadApps();
    for (const SidebarAppItem& item : apps) {
        m_sidebar->addApp(item);
    }
    m_sidebar->setPinnedApps(AppConfigStore::loadPinnedApps());
    m_rightQuickDock->setQuickApps(AppConfigStore::loadQuickApps());

    if (!restoreSession() && !apps.isEmpty()) {
        onAppActivated(apps.first());
    }
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    saveSession();
    QMainWindow::closeEvent(event);
}

void MainWindow::openNewTab(const QUrl& url, const QString& containerId, const QString& appId)
{
    auto* profile = m_profileManager->profileForContainer(containerId);
    auto* view = new QWebEngineView(m_tabStack);
    auto* page = new BmWebPage(profile, [this](const QUrl& internalUrl) {
        handleInternalUrl(internalUrl);
    }, view);
    if (m_globalDnd) {
        page->setAudioMuted(true);
    }
    view->setPage(page);
    view->setUrl(url);
    attachWebContextMenu(view);

    m_tabStack->addWidget(view);
    m_tabs.append({view, containerId, appId, I18n::tr("Új fül", "New Tab"), QDateTime::currentDateTimeUtc(), false, false, false, QPixmap(), 0});

    connect(view, &QWebEngineView::titleChanged, this, [this, view, appId](const QString& title) {
        for (int i = 0; i < m_tabs.size(); ++i) {
            if (m_tabs.at(i).view == view) {
                m_tabs[i].title = title.isEmpty() ? I18n::tr("Betöltés…", "Loading…") : title;
                const int barIdx = m_visibleTabIndices.indexOf(i);
                if (barIdx >= 0) {
                    const QString label = formatTabLabel(m_tabs.at(i));
                    m_tabBar->setTabText(barIdx, label);
                    if (auto* item = m_verticalTabsList->item(barIdx)) {
                        item->setText(label);
                    }
                }
                break;
            }
        }
        if (!appId.isEmpty() && !m_globalDnd) {
            m_sidebar->setUnreadBadge(appId, extractUnreadBadge(title));
        }
        if (view == currentWebView()) {
            m_rightPanel->setCurrentPageTitle(title);
        }
    });

    connect(view, &QWebEngineView::iconChanged, this, [this, view](const QIcon& icon) {
        for (int i = 0; i < m_tabs.size(); ++i) {
            if (m_tabs.at(i).view == view) {
                const int barIdx = m_visibleTabIndices.indexOf(i);
                if (barIdx >= 0) {
                    m_tabBar->setTabIcon(barIdx, icon);
                    if (auto* item = m_verticalTabsList->item(barIdx)) {
                        item->setIcon(icon);
                    }
                }
                break;
            }
        }
    });

    connect(view, &QWebEngineView::urlChanged, this, [this, view](const QUrl& newUrl) {
        if (view == currentWebView()) {
            m_urlBar->setText(newUrl.toString());
            m_rightPanel->setCurrentUrl(newUrl);
        }
        syncSidebarState();
    });

    connect(view, &QWebEngineView::loadFinished, this, [this, view](bool ok) {
        if (ok) {
            if (view->url().toString() == QLatin1String("about:blank")) {
                applyBlankWallpaper(view);
            } else {
                BookmarkStore::recordVisit(view->title(), view->url());
                refreshUrlCompleter();
            }
            for (int i = 0; i < m_tabs.size(); ++i) {
                if (m_tabs.at(i).view == view) {
                    captureTabThumbnail(i);
                    break;
                }
            }
        }
    });

    rebuildTabBarForContainer(m_activeContainerId, view);
    syncSidebarState();
}

void MainWindow::openPrivateTab()
{
    auto* profile = m_profileManager->privateProfile();
    auto* view = new QWebEngineView(m_tabStack);
    auto* page = new BmWebPage(profile, [this](const QUrl& internalUrl) {
        handleInternalUrl(internalUrl);
    }, view);
    if (m_globalDnd) {
        page->setAudioMuted(true);
    }
    view->setPage(page);
    view->setUrl(QUrl(m_settings.homepage));

    m_tabStack->addWidget(view);
    m_tabs.append({view, m_activeContainerId, m_activeAppId, QStringLiteral("🕵 Privát fül"), QDateTime::currentDateTimeUtc(), false, false, false, QPixmap(), 0});

    connect(view, &QWebEngineView::titleChanged, this, [this, view](const QString& title) {
        for (int i = 0; i < m_tabs.size(); ++i) {
            if (m_tabs.at(i).view == view) {
                m_tabs[i].title = QStringLiteral("🕵 ") + (title.isEmpty() ? QStringLiteral("Privát") : title);
                const int barIdx = m_visibleTabIndices.indexOf(i);
                if (barIdx >= 0) {
                    const QString label = formatTabLabel(m_tabs.at(i));
                    m_tabBar->setTabText(barIdx, label);
                    if (auto* item = m_verticalTabsList->item(barIdx)) {
                        item->setText(label);
                    }
                }
                break;
            }
        }
    });

    connect(view, &QWebEngineView::urlChanged, this, [this, view](const QUrl& newUrl) {
        if (view == currentWebView()) {
            m_urlBar->setText(newUrl.toString());
            m_rightPanel->setCurrentUrl(newUrl);
        }
    });

    connect(view, &QWebEngineView::loadFinished, this, [this, view](bool ok) {
        if (ok && view->url().toString() == QLatin1String("about:blank")) {
            applyBlankWallpaper(view);
        }
    });

    rebuildTabBarForContainer(m_activeContainerId, view);
}

void MainWindow::setupMenuBar()
{
    auto* fileMenu = menuBar()->addMenu(I18n::tr("&Fájl", "&File"));
    fileMenu->addAction(I18n::tr("Új fül", "New Tab"), QKeySequence(QStringLiteral("Ctrl+T")), this, [this]() {
        openNewTab(QUrl(m_settings.homepage), m_activeContainerId, m_activeAppId);
    });
    fileMenu->addAction(I18n::tr("Új privát fül", "New Private Tab"), QKeySequence(QStringLiteral("Ctrl+Shift+N")), this, &MainWindow::openPrivateTab);
    fileMenu->addAction(I18n::tr("Bezárt fül újranyitása", "Reopen Closed Tab"), QKeySequence(QStringLiteral("Ctrl+Shift+T")), this, &MainWindow::reopenLastClosedTab);
    fileMenu->addAction(I18n::tr("Globális kereső", "Global Search"), QKeySequence(QStringLiteral("Ctrl+K")), this, &MainWindow::openCommandPalette);
    fileMenu->addAction(I18n::tr("Keresés a lapokon", "Search Tabs"), this, &MainWindow::openTabSearchPopup);
    fileMenu->addAction(I18n::tr("Képernyőmentés", "Web Capture"), QKeySequence(QStringLiteral("Ctrl+Shift+S")), this, &MainWindow::captureCurrentPage);
    fileMenu->addSeparator();
    fileMenu->addAction(I18n::tr("Kilépés", "Exit"), QKeySequence(QStringLiteral("Ctrl+Q")), this, &QWidget::close);

    auto* viewMenu = menuBar()->addMenu(I18n::tr("&Nézet", "&View"));
    viewMenu->addAction(I18n::tr("Menüsáv elrejtése / mutatása", "Toggle Menu Bar"), QKeySequence(QStringLiteral("Ctrl+M")), this, &MainWindow::toggleMenuBar);
    viewMenu->addAction(I18n::tr("Könyvjelzősáv elrejtése / mutatása", "Toggle Bookmarks Bar"), QKeySequence(QStringLiteral("Ctrl+Shift+B")), this, &MainWindow::toggleBookmarksBar);
    viewMenu->addAction(I18n::tr("Kompakt mód", "Compact Mode"), QKeySequence(QStringLiteral("Ctrl+Shift+C")), this, &MainWindow::toggleCompactMode);
    viewMenu->addAction(I18n::tr("Fókusz mód (teljes fókusz)", "Focus Mode"), QKeySequence(QStringLiteral("Ctrl+Shift+F")), this, &MainWindow::toggleFocusMode);
    viewMenu->addAction(I18n::tr("Függőleges fülek", "Vertical Tabs"), QKeySequence(QStringLiteral("Ctrl+Shift+V")), this, &MainWindow::toggleVerticalTabs);
    viewMenu->addAction(I18n::tr("Osztott nézet", "Split View"), this, [this]() {
        m_splitButton->click();
    });
    viewMenu->addAction(I18n::tr("Oldalsó panel", "Side Panel"), this, [this]() {
        m_panelButton->click();
    });
    QAction* darkAct = viewMenu->addAction(I18n::tr("Kényszerített sötét mód", "Forced Dark Mode"));
    darkAct->setCheckable(true);
    connect(darkAct, &QAction::toggled, this, [this](bool checked) {
        m_profileManager->setForcedDarkMode(checked);
        if (auto* v = currentWebView()) {
            v->reload();
        }
    });
    viewMenu->addAction(I18n::tr("Olvasómód", "Reader Mode"), this, &MainWindow::toggleReaderMode);
    viewMenu->addAction(I18n::tr("Sötét / Világos téma váltása", "Toggle Dark / Light Theme"), this, &MainWindow::toggleTheme);

    auto* dockMenu = viewMenu->addMenu(I18n::tr("Jobb oldalsáv", "Right Quick Dock"));
    auto setDockMode = [this](const QString& mode) {
        m_settings.rightDockMode = mode;
        m_settings.save();
        m_rightQuickDock->setDisplayMode(mode);
    };
    dockMenu->addAction(I18n::tr("Mindig látszik", "Always Visible"), this, [setDockMode]() { setDockMode(QStringLiteral("always")); });
    dockMenu->addAction(I18n::tr("Egérre megjelenik", "Show on Hover"), this, [setDockMode]() { setDockMode(QStringLiteral("hover")); });
    dockMenu->addAction(I18n::tr("Sosem", "Never"), this, [setDockMode]() { setDockMode(QStringLiteral("never")); });
    viewMenu->addSeparator();
    viewMenu->addAction(I18n::tr("Keresés az oldalon", "Find in Page"), QKeySequence(QStringLiteral("Ctrl+F")), this, &MainWindow::toggleFindBar);
    viewMenu->addAction(I18n::tr("Nagyítás", "Zoom In"), QKeySequence(QStringLiteral("Ctrl++")), this, [this]() {
        if (auto* v = currentWebView()) v->setZoomFactor(v->zoomFactor() + 0.1);
    });
    viewMenu->addAction(I18n::tr("Kicsinyítés", "Zoom Out"), QKeySequence(QStringLiteral("Ctrl+-")), this, [this]() {
        if (auto* v = currentWebView()) v->setZoomFactor(qMax(0.25, v->zoomFactor() - 0.1));
    });
    viewMenu->addAction(I18n::tr("Alapméret", "Reset Zoom"), QKeySequence(QStringLiteral("Ctrl+0")), this, [this]() {
        if (auto* v = currentWebView()) v->setZoomFactor(1.0);
    });

    m_bookmarksMenu = menuBar()->addMenu(I18n::tr("&Könyvjelzők", "&Bookmarks"));
    refreshBookmarksMenu();

    auto* extMenu = menuBar()->addMenu(I18n::tr("&Bővítmények", "&Extensions"));
    extMenu->addAction(I18n::tr("Bővítmények és Kiegészítők (.js / .crx / .xpi)...", "Extensions & Plugins (.js / .crx / .xpi)..."), this, &MainWindow::onExtensionsRequested);
    extMenu->addAction(I18n::tr("UserScriptek újratöltése (extensions/*.js)", "Reload UserScripts (extensions/*.js)"), this, [this]() {
        m_profileManager->reloadUserScripts();
        statusBar()->showMessage(I18n::tr("UserScriptek újratöltve.", "UserScripts reloaded."), 3500);
    });
    extMenu->addAction(I18n::tr("Bővítmények mappa megnyitása", "Open Extensions Folder"), this, []() {
        PortablePaths::ensureDirectories();
        QDesktopServices::openUrl(QUrl::fromLocalFile(PortablePaths::extensionsDir()));
    });

    auto* toolsMenu = menuBar()->addMenu(I18n::tr("&Eszközök", "&Tools"));
    toolsMenu->addAction(I18n::tr("Letöltések mappa megnyitása", "Open Downloads Folder"), QKeySequence(QStringLiteral("Ctrl+J")), this, []() {
        PortablePaths::ensureDirectories();
        QDesktopServices::openUrl(QUrl::fromLocalFile(PortablePaths::downloadsDir()));
    });
    toolsMenu->addAction(I18n::tr("Jelszókezelő...", "Password Manager..."), this, &MainWindow::onPasswordManagerRequested);
    toolsMenu->addAction(I18n::tr("Fejlesztői eszközök (F12)", "Developer Tools (F12)"), this, &MainWindow::toggleDevTools);
    toolsMenu->addAction(I18n::tr("Elem vizsgálata (Ctrl+Shift+I)", "Inspect Element (Ctrl+Shift+I)"), this, &MainWindow::inspectElement);
    toolsMenu->addAction(I18n::tr("Inaktív fülek altatása most", "Sleep Inactive Tabs Now"), this, [this]() {
        const int savedTimeout = m_sleepTimeoutMinutes;
        m_sleepTimeoutMinutes = 0;
        sleepInactiveTabs();
        m_sleepTimeoutMinutes = savedTimeout;
    });
    toolsMenu->addSeparator();
    toolsMenu->addAction(I18n::tr("Beállítások...", "Settings..."), this, &MainWindow::onSettingsRequested);

    auto* helpMenu = menuBar()->addMenu(I18n::tr("&Súgó", "&Help"));
    helpMenu->addAction(I18n::tr("Névjegy", "About"), this, [this]() {
        QMessageBox::about(
            this,
            QStringLiteral("BM::SafeBrowser()"),
            QStringLiteral("BM::SafeBrowser() v%1 Portable — Blink/Qt WebEngine\n\n"
                           "• Sidekick / Wavebox izolált konténerek és appok\n"
                           "• Dissenter URL kommentréteg\n"
                           "• Zen / Edge / Brave produktivitási eszközök")
                .arg(QApplication::applicationVersion())
        );
    });
}

void MainWindow::toggleMenuBar()
{
    const bool visible = !menuBar()->isVisible();
    menuBar()->setVisible(visible);
    m_settings.showMenuBar = visible;
    m_settings.save();
}

void MainWindow::toggleFindBar()
{
    const bool show = !m_findBar->isVisible();
    m_findBar->setVisible(show);
    if (show) {
        m_findEdit->setFocus();
        m_findEdit->selectAll();
    } else if (auto* v = currentWebView()) {
        v->findText(QString());
    }
}

void MainWindow::toggleTheme()
{
    m_settings.theme = Theme::isLight(m_settings.theme)
        ? QStringLiteral("dark")
        : QStringLiteral("light");
    m_settings.save();
    Theme::apply(qApp, m_settings.theme);

    if (auto* view = currentWebView(); view && view->url().toString() == QLatin1String("about:blank")) {
        applyBlankWallpaper(view);
    }
}

void MainWindow::onExtensionsRequested()
{
    ExtensionsDialog dlg(this);
    dlg.exec();
}

void MainWindow::onPasswordManagerRequested()
{
    PasswordManagerDialog dlg(this);
    dlg.exec();
}

void MainWindow::reopenLastClosedTab()
{
    if (m_closedTabs.isEmpty()) {
        statusBar()->showMessage(I18n::tr("Nincs visszahozható bezárt fül.", "No closed tabs to reopen."), 2500);
        return;
    }
    const ClosedTabEntry entry = m_closedTabs.takeLast();
    m_activeContainerId = entry.containerId;
    m_activeAppId = entry.appId;
    m_sidebar->setActiveApp(entry.appId);
    openNewTab(entry.url, entry.containerId, entry.appId);
}

void MainWindow::toggleMuteCurrentTab()
{
    auto* view = currentWebView();
    if (!view) {
        return;
    }
    for (int i = 0; i < m_tabs.size(); ++i) {
        if (m_tabs.at(i).view == view) {
            m_tabs[i].isMuted = !m_tabs[i].isMuted;
            if (auto* page = view->page()) {
                page->setAudioMuted(m_tabs[i].isMuted);
            }
            const int barIdx = m_visibleTabIndices.indexOf(i);
            if (barIdx >= 0) {
                m_tabBar->setTabText(barIdx, formatTabLabel(m_tabs.at(i)));
            }
            break;
        }
    }
}

void MainWindow::toggleReaderMode()
{
    auto* view = currentWebView();
    if (!view || !view->page() || view->url().toString() == QLatin1String("about:blank")) {
        m_readerButton->setChecked(false);
        return;
    }

    if (!m_readerButton->isChecked()) {
        view->reload();
        return;
    }

    const QString bg = Theme::isLight(m_settings.theme) ? QStringLiteral("#faf8f5") : QStringLiteral("#181a1f");
    const QString fg = Theme::isLight(m_settings.theme) ? QStringLiteral("#1f2328") : QStringLiteral("#e2e5ea");

    const QString js = QStringLiteral(
        "(function(){"
        "  var root = document.querySelector('article') || document.querySelector('main') || document.body;"
        "  if (!root) return;"
        "  var title = document.title || '';"
        "  var content = root.innerHTML;"
        "  document.head.innerHTML = '<meta charset=\"utf-8\"><style>"
        "    body { background: %1; color: %2; font-family: Georgia, serif; font-size: 19px; line-height: 1.7; "
        "           max-width: 740px; margin: 48px auto; padding: 0 24px; }"
        "    img, video { max-width: 100%%; height: auto; border-radius: 8px; }"
        "    a { color: #4ea1ff; }"
        "    h1, h2, h3 { font-family: system-ui, sans-serif; line-height: 1.3; }"
        "  </style>';"
        "  document.body.innerHTML = '<h1>' + title.replace(/</g,'&lt;') + '</h1><hr>' + content;"
        "})();"
    ).arg(bg, fg);

    view->page()->runJavaScript(js);
}

void MainWindow::toggleDevTools()
{
    auto* view = currentWebView();
    if (!view || !view->page()) {
        return;
    }
    const bool show = !m_devToolsView->isVisible();
    if (show) {
        const bool isDark = !Theme::isLight(m_settings.theme);
        m_devToolsView->page()->setBackgroundColor(isDark ? QColor(QStringLiteral("#202124")) : QColor(QStringLiteral("#ffffff")));
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
        m_devToolsView->page()->settings()->setAttribute(QWebEngineSettings::ForceDarkMode, isDark);
#endif
        view->page()->setDevToolsPage(m_devToolsView->page());
    } else {
        view->page()->setDevToolsPage(nullptr);
    }
    m_devToolsView->setVisible(show);
}

void MainWindow::inspectElement()
{
    auto* view = currentWebView();
    if (!view || !view->page()) {
        return;
    }
    if (m_devToolsView->isVisible()) {
        toggleDevTools();
        return;
    }
    toggleDevTools();
    view->triggerPageAction(QWebEnginePage::InspectElement);
}

void MainWindow::toggleFullScreen()
{
    if (isFullScreen()) {
        showNormal();
    } else {
        showFullScreen();
    }
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_tabBar && event->type() == QEvent::MouseButtonPress) {
        auto* me = static_cast<QMouseEvent*>(event);
        if (me->button() == Qt::LeftButton && (me->modifiers() & Qt::AltModifier)) {
            const int barIdx = m_tabBar->tabAt(me->pos());
            if (barIdx >= 0 && barIdx < m_visibleTabIndices.size()) {
                const TabEntry& t = m_tabs.at(m_visibleTabIndices.at(barIdx));
                if (t.view && t.view->url().isValid()) {
                    openUrlInSplitView(t.view->url(), t.containerId);
                    return true;
                }
            }
        }
    }

    if (event->type() == QEvent::KeyPress) {
        auto* ke = static_cast<QKeyEvent*>(event);
        const Qt::KeyboardModifiers mods = ke->modifiers();
        if (ke->key() == Qt::Key_F12 && mods == Qt::NoModifier) {
            toggleDevTools();
            return true;
        }
        if (ke->key() == Qt::Key_F11 && mods == Qt::NoModifier) {
            toggleFullScreen();
            return true;
        }
        if (ke->key() == Qt::Key_I && mods == (Qt::ControlModifier | Qt::ShiftModifier)) {
            inspectElement();
            return true;
        }
        if (ke->key() == Qt::Key_U && mods == Qt::ControlModifier) {
            viewPageSource();
            return true;
        }
        if (ke->key() == Qt::Key_Escape && mods == Qt::ShiftModifier) {
            openTaskManager();
            return true;
        }
        if (ke->key() == Qt::Key_S && mods == Qt::ControlModifier) {
            savePageAs();
            return true;
        }
        if (ke->key() == Qt::Key_D && mods == (Qt::ControlModifier | Qt::ShiftModifier)) {
            bookmarkAllTabs();
            return true;
        }
        if (!QApplication::activeModalWidget() && !QApplication::activePopupWidget()) {
            if (ke->key() == Qt::Key_F && mods == (Qt::ControlModifier | Qt::ShiftModifier)) {
                toggleFocusMode();
                return true;
            }
            if (ke->key() == Qt::Key_A && mods == (Qt::ControlModifier | Qt::ShiftModifier)) {
                openTabSearchPopup();
                return true;
            }
            if (ke->key() == Qt::Key_S && mods == Qt::AltModifier) {
                openCommandPalette();
                return true;
            }
            if (ke->key() == Qt::Key_W && mods == Qt::ControlModifier) {
                if (m_tabBar && m_tabBar->currentIndex() >= 0) {
                    onTabCloseRequested(m_tabBar->currentIndex());
                }
                return true;
            }
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::viewPageSource()
{
    auto* view = currentWebView();
    if (!view || !view->url().isValid()) {
        return;
    }
    const QString urlStr = view->url().toString();
    if (urlStr.startsWith(QStringLiteral("view-source:"))) {
        return;
    }
    openNewTab(QUrl(QStringLiteral("view-source:") + urlStr), m_activeContainerId, m_activeAppId);
}

void MainWindow::attachWebContextMenu(QWebEngineView* view)
{
    view->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(view, &QWidget::customContextMenuRequested, this, [this, view](const QPoint& pos) {
        QMenu* menu = view->createStandardContextMenu();
        if (!menu) {
            menu = new QMenu(view);
        }

        const QString selected = view->selectedText().trimmed();
        if (!selected.isEmpty()) {
            menu->addSeparator();
            const QString preview = selected.size() > 24 ? selected.left(22) + QStringLiteral("…") : selected;
            menu->addAction(
                I18n::tr("🔍 Keresés új fülön: „%1”", "🔍 Search in new tab: \"%1\"").arg(preview),
                this,
                [this, selected]() {
                    openNewTab(normalizeUrl(selected), m_activeContainerId, m_activeAppId);
                }
            );
        }

        if (auto* req = view->lastContextMenuRequest(); req && req->linkUrl().isValid()) {
            const QUrl linkUrl = req->linkUrl();
            menu->addAction(I18n::tr("🧹 Tiszta link másolása", "🧹 Copy Clean Link"), this, [linkUrl]() {
                QUrl clean = linkUrl;
                clean.setFragment(QString());
                if (auto* cb = QGuiApplication::clipboard()) {
                    cb->setText(clean.toString(QUrl::RemoveQuery));
                }
            });

            QMenu* openInMenu = menu->addMenu(I18n::tr("📦 Megnyitás másik konténerben", "📦 Open in Container"));
            for (const SidebarAppItem& item : m_sidebar->items()) {
                if (!item.enabled) continue;
                openInMenu->addAction(item.title, this, [this, linkUrl, item]() {
                    m_activeContainerId = item.containerId;
                    m_activeAppId = item.id;
                    m_sidebar->setActiveApp(item.id);
                    openNewTab(linkUrl, item.containerId, item.id);
                });
            }
        }

        menu->exec(view->mapToGlobal(pos));
        menu->deleteLater();
    });
}

QString MainWindow::resolveWallpaperFile() const
{
    if (!m_settings.wallpaperPath.isEmpty() && QFileInfo::exists(m_settings.wallpaperPath)) {
        return m_settings.wallpaperPath;
    }

    QDir dir(PortablePaths::wallpapersDir());
    if (dir.exists()) {
        const QStringList images = dir.entryList(
            {QStringLiteral("*.png"), QStringLiteral("*.jpg"), QStringLiteral("*.jpeg"), QStringLiteral("*.webp"), QStringLiteral("*.svg")},
            QDir::Files
        );
        if (!images.isEmpty()) {
            return dir.filePath(images.first());
        }
    }
    return QString();
}

void MainWindow::applyBlankWallpaper(QWebEngineView* view)
{
    if (!view || !view->page()) {
        return;
    }

    const QString wallpaperFile = resolveWallpaperFile();
    if (wallpaperFile.isEmpty()) {
        const QString bgHex = Theme::isLight(m_settings.theme) ? QStringLiteral("#f4f6f9") : QStringLiteral("#14161a");
        view->page()->runJavaScript(QStringLiteral(
            "document.documentElement.style.background = '%1';"
            "if (document.body) { document.body.style.background = '%1'; document.body.style.margin = '0'; }"
        ).arg(bgHex));
    } else {
        QFile file(wallpaperFile);
        if (file.open(QIODevice::ReadOnly)) {
            const QByteArray b64 = file.readAll().toBase64();
            const QString ext = QFileInfo(wallpaperFile).suffix().toLower();
            QString mime = QStringLiteral("image/png");
            if (ext == QLatin1String("jpg") || ext == QLatin1String("jpeg")) {
                mime = QStringLiteral("image/jpeg");
            } else if (ext == QLatin1String("webp")) {
                mime = QStringLiteral("image/webp");
            } else if (ext == QLatin1String("svg")) {
                mime = QStringLiteral("image/svg+xml");
            }

            const QString js = QStringLiteral(
                "if (document.body) {"
                "  document.body.style.margin = '0';"
                "  document.body.style.minHeight = '100vh';"
                "  document.body.style.backgroundColor = '#14161a';"
                "  document.body.style.backgroundImage = \"url('data:%1;base64,%2')\";"
                "  document.body.style.backgroundSize = 'cover';"
                "  document.body.style.backgroundPosition = 'center center';"
                "  document.body.style.backgroundRepeat = 'no-repeat';"
                "}"
            ).arg(mime, QString::fromLatin1(b64));
            view->page()->runJavaScript(js);
        }
    }

    if (!m_settings.showSpeedDial) {
        return;
    }

    // Inject translucent Speed Dial overlay on about:blank
    QString tilesHtml;
    auto appendTile = [&tilesHtml](const QString& title, const QString& urlStr, const QString& iconText) {
        QString safeTitle = title.toHtmlEscaped();
        if (safeTitle.size() > 22) safeTitle = safeTitle.left(20) + QStringLiteral("…");
        const QString safeUrl = urlStr.toHtmlEscaped();
        const QString safeIcon = (iconText.isEmpty() || iconText.endsWith(QStringLiteral(".png")) || iconText.endsWith(QStringLiteral(".svg")))
            ? QStringLiteral("🌐")
            : iconText.toHtmlEscaped();
        tilesHtml += QStringLiteral(
            "<a class='tile' href='%1'><div class='icon'>%2</div><div class='lbl'>%3</div></a>"
        ).arg(safeUrl, safeIcon, safeTitle);
    };

    int tileCount = 0;
    for (const PinnedAppItem& app : m_sidebar->pinnedApps()) {
        if (app.containerId == m_activeContainerId && tileCount < 8) {
            appendTile(app.title, app.url.toString(), app.icon);
            tileCount++;
        }
    }
    for (const BookmarkItem& bm : BookmarkStore::loadBookmarks()) {
        if (tileCount >= 12) break;
        appendTile(bm.title, bm.url.toString(), QStringLiteral("★"));
        tileCount++;
    }
    for (const QuickAppItem& qa : m_rightQuickDock->quickApps()) {
        if (tileCount >= 12) break;
        appendTile(qa.title, qa.url.toString(), qa.icon);
        tileCount++;
    }

    const bool light = Theme::isLight(m_settings.theme);
    const QString cardBg = light ? QStringLiteral("rgba(255,255,255,0.80)") : QStringLiteral("rgba(22,25,31,0.78)");
    const QString textCol = light ? QStringLiteral("#1e2430") : QStringLiteral("#e6e8ec");
    const QString mutedCol = light ? QStringLiteral("#64748b") : QStringLiteral("#9aa3b4");
    const QString borderCol = light ? QStringLiteral("rgba(15,23,42,0.14)") : QStringLiteral("rgba(255,255,255,0.12)");
    QString searchAction = QStringLiteral("https://duckduckgo.com/");
    if (!m_settings.searchEngineTemplate.isEmpty()) {
        const QUrl engineUrl(m_settings.searchEngineTemplate.arg(QString()));
        if (engineUrl.isValid() && !engineUrl.scheme().isEmpty()) {
            searchAction = engineUrl.toString(QUrl::RemoveQuery);
        }
    }
    const QString searchPlaceholder = I18n::tr("Keresés a weben vagy URL...", "Search the web or enter URL...");

    int sleptCount = 0;
    for (const TabEntry& t : m_tabs) {
        if (t.isSleeping) sleptCount++;
    }
    const QString savedMemText = QStringLiteral("%1 MB").arg(m_savedMemoryMb);
    const QString savedMemSub = sleptCount > 0
        ? I18n::tr("Megtakarított memória (%1 alvó fül)", "Saved memory (%1 sleeping)").arg(sleptCount)
        : I18n::tr("Megtakarított memória", "Saved memory");

    QString activeWsTitle = m_activeContainerId;
    for (const SidebarAppItem& s : m_sidebar->items()) {
        if (s.containerId == m_activeContainerId) {
            activeWsTitle = s.title;
            break;
        }
    }

    const QString speedDialHtml = QStringLiteral(
        "<div id='bm-sd-wrap'>"
        "  <div class='sd-topbar'>"
        "    <div class='sd-mem'><span class='sd-mem-val'>%1</span><span class='sd-mem-lbl'>%2</span></div>"
        "    <div class='sd-top-links'>"
        "      <a class='sd-chip' href='bmsb://import'>📥 %3</a>"
        "      <a class='sd-chip' href='bmsb://search'>🔍 %4 (Ctrl+K)</a>"
        "      <a class='sd-chip' href='bmsb://customize'>⚙ %5</a>"
        "    </div>"
        "  </div>"
        "  <div class='sd-center'>"
        "    <div class='sd-clock-row'>"
        "      <div class='sd-time' id='bm-clock'>--:--</div>"
        "      <div class='sd-date' id='bm-date'></div>"
        "    </div>"
        "    <div class='sd-search-row'>"
        "      <form class='sd-search' action='%6' method='get'>"
        "        <input type='text' name='q' placeholder='%7' autofocus />"
        "      </form>"
        "      <a class='sd-palette-btn' href='bmsb://search'>Alt+S</a>"
        "    </div>"
        "    <a class='sd-ws-pill' href='bmsb://containers'>◫ %8: <b>%9</b></a>"
        "    <div class='sd-grid'>%10</div>"
        "  </div>"
        "  <a class='sd-customize-fab' href='bmsb://customize'>✎ %5</a>"
        "</div>"
    ).arg(
        savedMemText,
        savedMemSub.toHtmlEscaped(),
        I18n::tr("Könyvjelzők importálása", "Import bookmarks").toHtmlEscaped(),
        I18n::tr("Globális kereső", "Global Search").toHtmlEscaped(),
        I18n::tr("Testreszabás", "Customize").toHtmlEscaped(),
        searchAction.toHtmlEscaped(),
        searchPlaceholder.toHtmlEscaped(),
        I18n::tr("Aktív konténer", "Active container").toHtmlEscaped(),
        activeWsTitle.toHtmlEscaped(),
        tilesHtml
    );

    const QString speedDialCss = QStringLiteral(
        "#bm-sd-wrap { position: fixed; inset: 0; display: flex; flex-direction: column; justify-content: space-between; "
        "font-family: system-ui, sans-serif; color: %1; padding: 20px 26px; box-sizing: border-box; }"
        ".sd-topbar { display: flex; align-items: center; justify-content: space-between; gap: 12px; flex-wrap: wrap; }"
        ".sd-mem { display: flex; align-items: baseline; gap: 10px; padding: 8px 14px; border-radius: 12px; background: %2; border: 1px solid %3; backdrop-filter: blur(10px); }"
        ".sd-mem-val { font-size: 24px; font-weight: 700; letter-spacing: -0.5px; }"
        ".sd-mem-lbl { font-size: 12px; color: %4; }"
        ".sd-top-links { display: flex; align-items: center; gap: 8px; flex-wrap: wrap; }"
        ".sd-chip { padding: 6px 12px; border-radius: 10px; background: %2; border: 1px solid %3; color: %1; text-decoration: none; font-size: 12px; backdrop-filter: blur(10px); }"
        ".sd-chip:hover { border-color: #4ea1ff; }"
        ".sd-center { display: flex; flex-direction: column; align-items: center; justify-content: center; flex: 1; }"
        ".sd-clock-row { display: flex; align-items: center; gap: 16px; margin-bottom: 18px; text-shadow: 0 2px 10px rgba(0,0,0,0.45); }"
        ".sd-time { font-size: 46px; font-weight: 600; letter-spacing: -1px; }"
        ".sd-date { font-size: 15px; color: %4; }"
        ".sd-search-row { display: flex; align-items: center; gap: 8px; margin-bottom: 14px; }"
        ".sd-search input { width: min(500px, 76vw); padding: 12px 18px; border-radius: 24px; border: 1px solid %3; "
        "background: %2; color: %1; font-size: 15px; outline: none; backdrop-filter: blur(12px); }"
        ".sd-palette-btn { padding: 10px 14px; border-radius: 18px; background: %2; border: 1px solid %3; color: %4; text-decoration: none; font-size: 12px; font-weight: 600; }"
        ".sd-ws-pill { margin-bottom: 22px; padding: 5px 14px; border-radius: 16px; background: %2; border: 1px solid %3; color: %1; text-decoration: none; font-size: 12px; }"
        ".sd-grid { display: grid; grid-template-columns: repeat(auto-fit, minmax(115px, 1fr)); gap: 12px; width: min(680px, 90vw); }"
        ".tile { display: flex; flex-direction: column; align-items: center; justify-content: center; padding: 14px 10px; "
        "border-radius: 14px; background: %2; border: 1px solid %3; color: %1; text-decoration: none; "
        "backdrop-filter: blur(10px); transition: transform 0.12s ease; }"
        ".tile:hover { transform: translateY(-2px); }"
        ".tile .icon { font-size: 22px; margin-bottom: 6px; }"
        ".tile .lbl { font-size: 12px; text-align: center; word-break: break-word; }"
        ".sd-customize-fab { position: fixed; right: 22px; bottom: 20px; padding: 8px 14px; border-radius: 18px; "
        "background: %2; border: 1px solid %3; color: %1; text-decoration: none; font-size: 12px; backdrop-filter: blur(10px); }"
        ".sd-customize-fab:hover { border-color: #4ea1ff; }"
    ).arg(textCol, cardBg, borderCol, mutedCol);

    const QByteArray htmlB64 = speedDialHtml.toUtf8().toBase64();
    const QByteArray cssB64 = speedDialCss.toUtf8().toBase64();

    view->page()->runJavaScript(QStringLiteral(
        "(function(){"
        "  if (!document.body) return;"
        "  var old = document.getElementById('bm-sd-wrap'); if (old) old.remove();"
        "  var st = document.getElementById('bm-sd-css');"
        "  if (!st) { st = document.createElement('style'); st.id = 'bm-sd-css'; (document.head || document.documentElement).appendChild(st); }"
        "  st.textContent = new TextDecoder().decode(Uint8Array.from(atob('%1'), c => c.charCodeAt(0)));"
        "  document.body.insertAdjacentHTML('beforeend', new TextDecoder().decode(Uint8Array.from(atob('%2'), c => c.charCodeAt(0))));"
        "  function updClock(){"
        "    var d = new Date();"
        "    var ce = document.getElementById('bm-clock'); if (ce) ce.textContent = String(d.getHours()).padStart(2,'0') + ':' + String(d.getMinutes()).padStart(2,'0');"
        "    var de = document.getElementById('bm-date'); if (de) de.textContent = d.toLocaleDateString(undefined, { weekday:'short', year:'numeric', month:'long', day:'numeric' });"
        "  }"
        "  updClock(); if (!window.__bmClockTimer) { window.__bmClockTimer = setInterval(updClock, 15000); }"
        "})();"
    ).arg(QString::fromLatin1(cssB64), QString::fromLatin1(htmlB64)));
}

void MainWindow::rebuildTabBarForContainer(const QString& containerId, QWebEngineView* focusView)
{
    QSignalBlocker blocker(m_tabBar);
    QSignalBlocker verticalBlocker(m_verticalTabsList);
    while (m_tabBar->count() > 0) {
        m_tabBar->removeTab(0);
    }
    m_verticalTabsList->clear();
    m_visibleTabIndices.clear();

    int targetBarIndex = -1;
    for (int i = 0; i < m_tabs.size(); ++i) {
        if (m_tabs.at(i).containerId != containerId) {
            continue;
        }
        const QString label = formatTabLabel(m_tabs.at(i));
        const int barIdx = m_tabBar->addTab(label);
        if (m_tabs.at(i).view && !m_tabs.at(i).view->icon().isNull()) {
            m_tabBar->setTabIcon(barIdx, m_tabs.at(i).view->icon());
        }
        m_tabBar->setTabToolTip(barIdx, m_tabs.at(i).isSleeping
            ? QStringLiteral("Konténer: %1 (Alvó fül – memóriatakarékos)").arg(containerId)
            : QStringLiteral("Konténer: %1 (Alt+Katt = Split View)").arg(containerId));
        auto* listItem = new QListWidgetItem(label);
        if (m_tabs.at(i).view && !m_tabs.at(i).view->icon().isNull()) {
            listItem->setIcon(m_tabs.at(i).view->icon());
        }
        m_verticalTabsList->addItem(listItem);
        m_visibleTabIndices.append(i);

        if (m_tabs.at(i).view == focusView) {
            targetBarIndex = barIdx;
        }
    }

    if (targetBarIndex < 0 && !m_visibleTabIndices.isEmpty()) {
        targetBarIndex = 0;
    }

    if (targetBarIndex >= 0) {
        m_tabBar->setCurrentIndex(targetBarIndex);
        m_verticalTabsList->setCurrentRow(targetBarIndex);
        const int globalIdx = m_visibleTabIndices.at(targetBarIndex);
        wakeTab(globalIdx);
        QWebEngineView* view = m_tabs.at(globalIdx).view;
        m_tabStack->setCurrentWidget(view);
        m_urlBar->setText(view->url().toString());
        m_rightPanel->setCurrentUrl(view->url());
    }
    updateContainerPillVisual();
}

void MainWindow::navigateCurrentTab(const QString& inputText)
{
    if (auto* view = currentWebView()) {
        view->setUrl(normalizeUrl(inputText));
    }
}

void MainWindow::toggleSplitView()
{
    const bool showSplit = m_splitButton->isChecked();
    if (showSplit) {
        auto* desiredProfile = m_profileManager->profileForContainer(m_activeContainerId);
        if (m_splitView->page()->profile() != desiredProfile) {
            const QUrl currentSplitUrl = m_splitView->url();
            m_splitView->setPage(new QWebEnginePage(desiredProfile, m_splitView));
            m_splitView->setUrl(currentSplitUrl.isValid() ? currentSplitUrl : QUrl(m_settings.homepage));
        }
    }
    m_splitView->setVisible(showSplit);
}

void MainWindow::toggleRightPanel()
{
    m_rightPanel->setVisible(m_panelButton->isChecked());
}

void MainWindow::toggleCompactMode()
{
    m_compactMode = !m_compactMode;
    m_sidebar->setCompactModeChecked(m_compactMode);
    m_tabRowWidget->setVisible(!m_compactMode && !m_verticalTabsMode);
    m_navRowWidget->setVisible(!m_compactMode);
    m_bookmarksBarWidget->setVisible(!m_compactMode && m_settings.showBookmarksBar);
}

void MainWindow::toggleBookmarksBar()
{
    m_settings.showBookmarksBar = !m_settings.showBookmarksBar;
    m_settings.save();
    m_bookmarksBarWidget->setVisible(!m_compactMode && m_settings.showBookmarksBar);
}

void MainWindow::toggleVerticalTabs()
{
    m_verticalTabsMode = !m_verticalTabsMode;
    m_verticalTabsList->setVisible(!m_focusMode && m_verticalTabsMode);
    m_tabRowWidget->setVisible(!m_focusMode && !m_compactMode && !m_verticalTabsMode);
}

void MainWindow::toggleFocusMode()
{
    m_focusMode = !m_focusMode;
    m_sidebar->setVisible(!m_focusMode);
    m_rightQuickDock->setVisible(!m_focusMode && m_settings.rightDockMode != QLatin1String("never"));
    m_verticalTabsList->setVisible(!m_focusMode && m_verticalTabsMode);
    m_tabRowWidget->setVisible(!m_focusMode && !m_compactMode && !m_verticalTabsMode);
    m_navRowWidget->setVisible(!m_focusMode && !m_compactMode);
    m_bookmarksBarWidget->setVisible(!m_focusMode && !m_compactMode && m_settings.showBookmarksBar);
    menuBar()->setVisible(!m_focusMode && m_settings.showMenuBar);
    statusBar()->showMessage(m_focusMode
        ? I18n::tr("Fókusz mód aktív — kilépéshez: Ctrl+Shift+F", "Focus Mode active — press Ctrl+Shift+F to exit")
        : I18n::tr("Fókusz mód kikapcsolva.", "Focus Mode disabled."), 3500);
}

void MainWindow::toggleLeftSidebar()
{
    m_sidebar->setVisible(!m_sidebar->isVisible());
}

void MainWindow::clearBrowsingData()
{
    QFile::remove(QDir(PortablePaths::dataDir()).filePath(QStringLiteral("history.json")));
    if (auto* profile = m_profileManager->profileForContainer(m_activeContainerId)) {
        profile->clearHttpCache();
    }
    refreshUrlCompleter();
    statusBar()->showMessage(I18n::tr("Előzmények és gyorsítótár törölve.", "History and cache cleared."), 3500);
}

void MainWindow::printCurrentPage()
{
    auto* view = currentWebView();
    if (!view || !view->page()) {
        return;
    }
    const QString path = QFileDialog::getSaveFileName(
        this,
        I18n::tr("Mentés PDF-ként (Nyomtatás)", "Save as PDF (Print)"),
        QDir(PortablePaths::downloadsDir()).filePath(QStringLiteral("page.pdf")),
        QStringLiteral("PDF (*.pdf)")
    );
    if (!path.isEmpty()) {
        view->page()->printToPdf(path);
        statusBar()->showMessage(I18n::tr("PDF mentése folyamatban: %1", "Saving PDF: %1").arg(path), 4000);
    }
}

void MainWindow::savePageAs()
{
    auto* view = currentWebView();
    if (!view || !view->page()) {
        return;
    }
    const QString path = QFileDialog::getSaveFileName(
        this,
        I18n::tr("Oldal mentése másként", "Save Page As"),
        QDir(PortablePaths::downloadsDir()).filePath(QStringLiteral("page.html")),
        QStringLiteral("HTML (*.html *.htm)")
    );
    if (!path.isEmpty()) {
        view->page()->save(path);
        statusBar()->showMessage(I18n::tr("Oldal mentése: %1", "Saving page: %1").arg(path), 4000);
    }
}

void MainWindow::bookmarkAllTabs()
{
    QList<BookmarkItem> list = BookmarkStore::loadBookmarks();
    const QString folderName = I18n::tr("Fülek %1", "Tabs %1")
        .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm")));
    int count = 0;
    for (const TabEntry& t : m_tabs) {
        if (!t.view || !t.view->url().isValid() || t.view->url().toString() == QLatin1String("about:blank")) {
            continue;
        }
        list.prepend({t.title.isEmpty() ? t.view->url().toString() : t.title, t.view->url(), folderName});
        count++;
    }
    if (count > 0) {
        QStringList folders = BookmarkStore::loadFolders();
        if (!folders.contains(folderName)) {
            folders.append(folderName);
            BookmarkStore::saveFolders(folders);
        }
        BookmarkStore::saveBookmarks(list);
        rebuildBookmarksBar();
        refreshBookmarksMenu();
        refreshUrlCompleter();
    }
    statusBar()->showMessage(
        I18n::tr("%1 lap mentve a „%2” mappába.", "%1 tabs saved to folder \"%2\".").arg(count).arg(folderName),
        3500
    );
}

void MainWindow::renameWindow()
{
    QDialog dlg(this);
    dlg.setWindowTitle(I18n::tr("Ablak elnevezése", "Name Window"));
    dlg.setMinimumWidth(380);
    auto* form = new QFormLayout(&dlg);
    auto* edit = new QLineEdit(windowTitle(), &dlg);
    form->addRow(I18n::tr("Ablak címe:", "Window title:"), edit);
    auto* box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    connect(box, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(box, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    form->addRow(box);
    if (dlg.exec() == QDialog::Accepted && !edit->text().trimmed().isEmpty()) {
        setWindowTitle(edit->text().trimmed());
    }
}

void MainWindow::openTaskManager()
{
    QDialog dlg(this);
    dlg.setWindowTitle(I18n::tr("Feladatkezelő (Shift+Esc)", "Task Manager (Shift+Esc)"));
    dlg.resize(620, 380);

    auto* layout = new QVBoxLayout(&dlg);
    auto* listW = new QListWidget(&dlg);

    auto refresh = [&]() {
        listW->clear();
        for (int i = 0; i < m_tabs.size(); ++i) {
            const TabEntry& t = m_tabs.at(i);
            QStringList flags;
            if (t.view == currentWebView()) flags << I18n::tr("Aktív", "Active");
            if (t.isPinned) flags << QStringLiteral("📌");
            if (t.isMuted) flags << QStringLiteral("🔇");
            if (t.isSleeping) flags << QStringLiteral("💤 Alvó");
            const QString urlStr = t.view ? t.view->url().toString() : QString();
            auto* item = new QListWidgetItem(
                QStringLiteral("[%1] %2  (%3) — %4").arg(t.containerId, t.title, flags.join(QStringLiteral(", ")), urlStr)
            );
            item->setData(Qt::UserRole, i);
            listW->addItem(item);
        }
    };
    refresh();
    layout->addWidget(listW, 1);

    auto* row = new QHBoxLayout();
    auto* sleepBtn = new QPushButton(I18n::tr("💤 Altatás", "💤 Sleep"), &dlg);
    auto* focusBtn = new QPushButton(I18n::tr("Ugrás a fülre", "Focus Tab"), &dlg);
    connect(sleepBtn, &QPushButton::clicked, &dlg, [&]() {
        auto* item = listW->currentItem();
        if (!item) return;
        const int idx = item->data(Qt::UserRole).toInt();
        if (idx >= 0 && idx < m_tabs.size() && m_tabs[idx].view != currentWebView() && !m_tabs[idx].isPinned) {
            sleepTabAt(idx);
            refresh();
        }
    });
    connect(focusBtn, &QPushButton::clicked, &dlg, [&]() {
        auto* item = listW->currentItem();
        if (!item) return;
        const int idx = item->data(Qt::UserRole).toInt();
        if (idx >= 0 && idx < m_tabs.size()) {
            const TabEntry& t = m_tabs.at(idx);
            m_activeContainerId = t.containerId;
            m_activeAppId = t.appId;
            m_sidebar->setActiveApp(t.appId);
            rebuildTabBarForContainer(t.containerId, t.view);
            dlg.accept();
        }
    });
    row->addWidget(sleepBtn);
    row->addWidget(focusBtn);
    row->addStretch(1);
    layout->addLayout(row);

    auto* closeBox = new QDialogButtonBox(QDialogButtonBox::Close, &dlg);
    connect(closeBox, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    layout->addWidget(closeBox);
    dlg.exec();
}

void MainWindow::showShareQrDialog()
{
    auto* view = currentWebView();
    if (!view || !view->url().isValid()) {
        return;
    }
    const QString urlStr = view->url().toString();

    QDialog dlg(this);
    dlg.setWindowTitle(I18n::tr("QR-kód megosztás", "Share QR Code"));
    dlg.setMinimumWidth(360);

    auto* layout = new QVBoxLayout(&dlg);
    auto* qrLbl = new QLabel(&dlg);
    qrLbl->setAlignment(Qt::AlignCenter);

    QProcess proc;
    proc.start(QStringLiteral("qrencode"), {QStringLiteral("-t"), QStringLiteral("PNG"), QStringLiteral("-s"), QStringLiteral("7"), QStringLiteral("-o"), QStringLiteral("-"), urlStr});
    if (proc.waitForFinished(3000) && proc.exitCode() == 0) {
        QPixmap pm;
        if (pm.loadFromData(proc.readAllStandardOutput(), "PNG")) {
            qrLbl->setPixmap(pm);
        }
    }
    if (qrLbl->pixmap().isNull()) {
        qrLbl->setText(I18n::tr("QR-képhez telepítsd a `qrencode` csomagot.\nAddig is kimásolhatod a linket alább:", "Install `qrencode` for QR image rendering.\nYou can copy the URL below:"));
        qrLbl->setWordWrap(true);
    }

    auto* urlEdit = new QLineEdit(urlStr, &dlg);
    urlEdit->setReadOnly(true);
    auto* copyBtn = new QPushButton(I18n::tr("Link másolása", "Copy Link"), &dlg);
    connect(copyBtn, &QPushButton::clicked, &dlg, [urlStr]() {
        if (auto* cb = QGuiApplication::clipboard()) {
            cb->setText(urlStr);
        }
    });

    layout->addWidget(qrLbl);
    layout->addWidget(urlEdit);
    layout->addWidget(copyBtn);

    auto* closeBox = new QDialogButtonBox(QDialogButtonBox::Close, &dlg);
    connect(closeBox, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    layout->addWidget(closeBox);
    dlg.exec();
}

namespace {
QPixmap makeCircularAvatarPixmap(const QString& iconOrPath, int size)
{
    if (iconOrPath.isEmpty()) {
        return QPixmap();
    }
    QString resolved = iconOrPath;
    if (!QFileInfo::exists(resolved)) {
        const QString inAvatars = QDir(PortablePaths::avatarsDir()).filePath(iconOrPath);
        if (QFileInfo::exists(inAvatars)) {
            resolved = inAvatars;
        } else {
            return QPixmap();
        }
    }
    QPixmap src(resolved);
    if (src.isNull()) {
        return QPixmap();
    }
    QPixmap scaled = src.scaled(size, size, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    const int xOff = qMax(0, (scaled.width() - size) / 2);
    const int yOff = qMax(0, (scaled.height() - size) / 2);
    scaled = scaled.copy(xOff, yOff, size, size);

    QPixmap dest(size, size);
    dest.fill(Qt::transparent);
    QPainter painter(&dest);
    painter.setRenderHint(QPainter::Antialiasing, true);
    QPainterPath path;
    path.addEllipse(0, 0, size, size);
    painter.setClipPath(path);
    painter.drawPixmap(0, 0, scaled);
    return dest;
}
} // namespace

void MainWindow::updateProfileButtonVisual()
{
    if (!m_profileButton) {
        return;
    }
    const QList<UserProfileItem> profiles = AppConfigStore::loadUserProfiles();
    for (const UserProfileItem& p : profiles) {
        if (p.id == m_settings.activeProfileId) {
            const QPixmap pm = makeCircularAvatarPixmap(p.avatar, 24);
            if (!pm.isNull()) {
                m_profileButton->setIcon(QIcon(pm));
                m_profileButton->setIconSize(QSize(24, 24));
                m_profileButton->setText(QString());
            } else {
                m_profileButton->setIcon(QIcon());
                m_profileButton->setText(p.avatar.isEmpty() ? QStringLiteral("👤") : p.avatar);
            }
            m_profileButton->setToolTip(QStringLiteral("%1 (%2)").arg(I18n::tr("Profil", "Profile"), p.name));
            return;
        }
    }
    m_profileButton->setIcon(QIcon());
    m_profileButton->setText(QStringLiteral("👤"));
}

void MainWindow::switchUserProfile(const QString& profileId)
{
    if (profileId.isEmpty() || profileId == m_settings.activeProfileId) {
        return;
    }
    m_settings.activeProfileId = profileId;
    m_settings.save();
    m_profileManager->setActiveUserProfile(profileId);
    updateProfileButtonVisual();

    // Open a clean tab inside the newly activated profile's isolated storage
    openNewTab(QUrl(m_settings.homepage), m_activeContainerId, m_activeAppId);
    statusBar()->showMessage(I18n::tr("Profil átváltva.", "Switched profile."), 3000);
}

void MainWindow::onAddUserProfileRequested()
{
    QDialog dlg(this);
    dlg.setWindowTitle(I18n::tr("Új profil létrehozása", "Create New Profile"));
    dlg.setMinimumWidth(460);

    auto* form = new QFormLayout(&dlg);
    auto* nameEdit = new QLineEdit(&dlg);
    nameEdit->setPlaceholderText(I18n::tr("pl. Fejlesztő / Otthoni", "e.g. Developer / Home"));

    auto* avatarRow = new QHBoxLayout();
    auto* avatarEdit = new QLineEdit(QStringLiteral("🧑‍💻"), &dlg);
    auto* browseAvatarBtn = new QPushButton(I18n::tr("Kép tallózása...", "Browse image..."), &dlg);
    connect(browseAvatarBtn, &QPushButton::clicked, &dlg, [&dlg, avatarEdit]() {
        const QString chosen = QFileDialog::getOpenFileName(
            &dlg,
            I18n::tr("Profilkép kiválasztása", "Choose Profile Image"),
            QDir::homePath(),
            I18n::tr("Képek (*.png *.jpg *.jpeg *.webp *.svg)", "Images (*.png *.jpg *.jpeg *.webp *.svg)")
        );
        if (!chosen.isEmpty()) {
            avatarEdit->setText(chosen);
        }
    });
    avatarRow->addWidget(avatarEdit, 1);
    avatarRow->addWidget(browseAvatarBtn);

    auto* colorCombo = new QComboBox(&dlg);
    colorCombo->addItem(I18n::tr("Kék", "Blue"), QStringLiteral("#0d47a1"));
    colorCombo->addItem(I18n::tr("Zöld", "Green"), QStringLiteral("#1b5e20"));
    colorCombo->addItem(I18n::tr("Lila", "Purple"), QStringLiteral("#4a148c"));
    colorCombo->addItem(I18n::tr("Bordó", "Crimson"), QStringLiteral("#880e4f"));
    colorCombo->addItem(I18n::tr("Palaszürke", "Slate"), QStringLiteral("#263238"));

    form->addRow(I18n::tr("Profil neve:", "Profile name:"), nameEdit);
    form->addRow(I18n::tr("Avatar / Kép:", "Avatar / Image:"), avatarRow);
    form->addRow(I18n::tr("Fejléc színe:", "Banner color:"), colorCombo);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    form->addRow(buttons);

    if (dlg.exec() != QDialog::Accepted || nameEdit->text().trimmed().isEmpty()) {
        return;
    }

    QList<UserProfileItem> profiles = AppConfigStore::loadUserProfiles();
    const QString id = QStringLiteral("prof_%1").arg(QUuid::createUuid().toString(QUuid::Id128).left(6));
    QString avatar = avatarEdit->text().trimmed().isEmpty() ? QStringLiteral("👤") : avatarEdit->text().trimmed();
    if (QFileInfo::exists(avatar)) {
        PortablePaths::ensureDirectories();
        const QString destName = QStringLiteral("%1.%2").arg(id, QFileInfo(avatar).suffix().toLower());
        const QString destPath = QDir(PortablePaths::avatarsDir()).filePath(destName);
        QFile::remove(destPath);
        if (QFile::copy(avatar, destPath)) {
            avatar = destName;
        }
    }
    profiles.append({id, nameEdit->text().trimmed(), avatar, colorCombo->currentData().toString()});
    AppConfigStore::saveUserProfiles(profiles);
    switchUserProfile(id);
}

void MainWindow::onEditActiveUserProfileRequested()
{
    QList<UserProfileItem> profiles = AppConfigStore::loadUserProfiles();
    int activeIdx = 0;
    for (int i = 0; i < profiles.size(); ++i) {
        if (profiles.at(i).id == m_settings.activeProfileId) {
            activeIdx = i;
            break;
        }
    }
    if (profiles.isEmpty()) {
        return;
    }

    UserProfileItem current = profiles.at(activeIdx);
    QDialog dlg(this);
    dlg.setWindowTitle(I18n::tr("Profil szerkesztése", "Edit Profile"));
    dlg.setMinimumWidth(460);

    auto* form = new QFormLayout(&dlg);
    auto* nameEdit = new QLineEdit(current.name, &dlg);

    auto* avatarRow = new QHBoxLayout();
    auto* avatarEdit = new QLineEdit(current.avatar, &dlg);
    auto* browseAvatarBtn = new QPushButton(I18n::tr("Kép tallózása...", "Browse image..."), &dlg);
    connect(browseAvatarBtn, &QPushButton::clicked, &dlg, [&dlg, avatarEdit]() {
        const QString chosen = QFileDialog::getOpenFileName(
            &dlg,
            I18n::tr("Profilkép kiválasztása", "Choose Profile Image"),
            QDir::homePath(),
            I18n::tr("Képek (*.png *.jpg *.jpeg *.webp *.svg)", "Images (*.png *.jpg *.jpeg *.webp *.svg)")
        );
        if (!chosen.isEmpty()) {
            avatarEdit->setText(chosen);
        }
    });
    avatarRow->addWidget(avatarEdit, 1);
    avatarRow->addWidget(browseAvatarBtn);

    auto* colorCombo = new QComboBox(&dlg);
    colorCombo->addItem(I18n::tr("Kék", "Blue"), QStringLiteral("#0d47a1"));
    colorCombo->addItem(I18n::tr("Zöld", "Green"), QStringLiteral("#1b5e20"));
    colorCombo->addItem(I18n::tr("Lila", "Purple"), QStringLiteral("#4a148c"));
    colorCombo->addItem(I18n::tr("Bordó", "Crimson"), QStringLiteral("#880e4f"));
    colorCombo->addItem(I18n::tr("Palaszürke", "Slate"), QStringLiteral("#263238"));
    const int colorIdx = colorCombo->findData(current.bannerColor);
    if (colorIdx >= 0) {
        colorCombo->setCurrentIndex(colorIdx);
    }

    form->addRow(I18n::tr("Profil neve:", "Profile name:"), nameEdit);
    form->addRow(I18n::tr("Avatar / Kép:", "Avatar / Image:"), avatarRow);
    form->addRow(I18n::tr("Fejléc színe:", "Banner color:"), colorCombo);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    form->addRow(buttons);

    if (dlg.exec() != QDialog::Accepted || nameEdit->text().trimmed().isEmpty()) {
        return;
    }

    QString avatar = avatarEdit->text().trimmed().isEmpty() ? QStringLiteral("👤") : avatarEdit->text().trimmed();
    if (QFileInfo::exists(avatar) && QFileInfo(avatar).isAbsolute()) {
        PortablePaths::ensureDirectories();
        const QString destName = QStringLiteral("%1.%2").arg(current.id, QFileInfo(avatar).suffix().toLower());
        const QString destPath = QDir(PortablePaths::avatarsDir()).filePath(destName);
        QFile::remove(destPath);
        if (QFile::copy(avatar, destPath)) {
            avatar = destName;
        }
    }

    profiles[activeIdx].name = nameEdit->text().trimmed();
    profiles[activeIdx].avatar = avatar;
    profiles[activeIdx].bannerColor = colorCombo->currentData().toString();
    AppConfigStore::saveUserProfiles(profiles);
    updateProfileButtonVisual();
}

void MainWindow::buildProfileMenu(QMenu* menu)
{
    menu->clear();

    const QList<UserProfileItem> profiles = AppConfigStore::loadUserProfiles();
    UserProfileItem activeProfile{QStringLiteral("default"), I18n::tr("Alap profil", "Default Profile"), QStringLiteral("👤"), QStringLiteral("#0d47a1")};
    for (const UserProfileItem& p : profiles) {
        if (p.id == m_settings.activeProfileId) {
            activeProfile = p;
            break;
        }
    }

    const bool light = Theme::isLight(m_settings.theme);
    const QString bannerBg = light ? QStringLiteral("#dbeafe") : activeProfile.bannerColor;
    const QString cardBorder = light ? QStringLiteral("#cbd5e1") : QStringLiteral("#2f3542");
    const QString pillBg = light ? QStringLiteral("#2563eb") : QStringLiteral("#a8c7fa");
    const QString pillFg = light ? QStringLiteral("#ffffff") : QStringLiteral("#062e6f");

    auto* cardWidget = new QWidget(menu);
    cardWidget->setMinimumWidth(290);
    auto* cardLayout = new QVBoxLayout(cardWidget);
    cardLayout->setContentsMargins(0, 0, 0, 8);
    cardLayout->setSpacing(10);

    // 1. Colored User Profile Header Banner (matching profilemenu.png)
    auto* banner = new QWidget(cardWidget);
    banner->setStyleSheet(QStringLiteral("background-color: %1; border-top-left-radius: 6px; border-top-right-radius: 6px;").arg(bannerBg));
    auto* bannerLayout = new QVBoxLayout(banner);
    bannerLayout->setContentsMargins(14, 12, 14, 14);
    bannerLayout->setSpacing(8);

    auto* nameLbl = new QLabel(activeProfile.name, banner);
    nameLbl->setAlignment(Qt::AlignCenter);
    nameLbl->setStyleSheet(QStringLiteral("font-weight: 700; font-size: 15px; background: transparent;"));
    bannerLayout->addWidget(nameLbl, 0, Qt::AlignHCenter);

    auto* avatarRow = new QHBoxLayout();
    avatarRow->setContentsMargins(0, 0, 0, 0);
    auto* leftSpacer = new QWidget(banner);
    leftSpacer->setFixedSize(28, 28);
    leftSpacer->setStyleSheet(QStringLiteral("background: transparent;"));

    auto* avatarLbl = new QLabel(banner);
    avatarLbl->setAlignment(Qt::AlignCenter);
    avatarLbl->setFixedSize(56, 56);
    avatarLbl->setStyleSheet(QStringLiteral("background-color: rgba(0,0,0,0.28); border-radius: 28px; font-size: 24px;"));
    const QPixmap avatarPm = makeCircularAvatarPixmap(activeProfile.avatar, 56);
    if (!avatarPm.isNull()) {
        avatarLbl->setPixmap(avatarPm);
    } else {
        avatarLbl->setText(activeProfile.avatar.isEmpty() ? QStringLiteral("👤") : activeProfile.avatar);
    }

    auto* editBtn = new QToolButton(banner);
    editBtn->setText(QStringLiteral("✎"));
    editBtn->setFixedSize(28, 28);
    editBtn->setToolTip(I18n::tr("Profil szerkesztése", "Edit profile"));
    editBtn->setStyleSheet(QStringLiteral("background: transparent; border: none; font-size: 15px;"));
    connect(editBtn, &QToolButton::clicked, this, [this, menu]() { menu->close(); onEditActiveUserProfileRequested(); });

    avatarRow->addWidget(leftSpacer);
    avatarRow->addStretch(1);
    avatarRow->addWidget(avatarLbl);
    avatarRow->addStretch(1);
    avatarRow->addWidget(editBtn, 0, Qt::AlignTop);
    bannerLayout->addLayout(avatarRow);
    cardLayout->addWidget(banner);

    // 2. Three circular quick-access pills (Passwords, Bookmarks, Reading List)
    auto* pillRow = new QHBoxLayout();
    pillRow->setSpacing(12);
    auto makeCirclePill = [&](const QString& icon, const QString& tip) {
        auto* btn = new QToolButton(cardWidget);
        btn->setText(icon);
        btn->setToolTip(tip);
        btn->setFixedSize(36, 36);
        btn->setStyleSheet(QStringLiteral("border-radius: 18px; background-color: rgba(78,161,255,0.22); border: 1px solid %1;").arg(cardBorder));
        return btn;
    };

    auto* passBtn = makeCirclePill(QStringLiteral("🔑"), I18n::tr("Jelszavak", "Passwords"));
    connect(passBtn, &QToolButton::clicked, this, [this, menu]() { menu->close(); onPasswordManagerRequested(); });
    auto* bmBtn = makeCirclePill(QStringLiteral("★"), I18n::tr("Könyvjelző mentése", "Bookmark Page"));
    connect(bmBtn, &QToolButton::clicked, this, [this, menu]() { menu->close(); toggleBookmarkCurrentPage(); });
    auto* rlBtn = makeCirclePill(QStringLiteral("📖"), I18n::tr("Olvasási lista", "Reading List"));
    connect(rlBtn, &QToolButton::clicked, this, [this, menu]() {
        menu->close();
        if (!m_panelButton->isChecked()) m_panelButton->click();
    });

    pillRow->addStretch(1);
    pillRow->addWidget(passBtn);
    pillRow->addWidget(bmBtn);
    pillRow->addWidget(rlBtn);
    pillRow->addStretch(1);
    cardLayout->addLayout(pillRow);

    // 3. Boxed Card: Container Storage / Cache action
    auto* cacheBox = new QFrame(cardWidget);
    cacheBox->setStyleSheet(QStringLiteral("QFrame { border: 1px solid %1; border-radius: 10px; margin: 0 10px; }").arg(cardBorder));
    auto* cacheLayout = new QVBoxLayout(cacheBox);
    cacheLayout->setContentsMargins(12, 10, 12, 10);
    cacheLayout->setSpacing(8);
    auto* cacheTitle = new QLabel(I18n::tr("Izolált konténer gyorsítótár", "Isolated container cache"), cacheBox);
    cacheTitle->setAlignment(Qt::AlignCenter);
    cacheTitle->setStyleSheet(QStringLiteral("border: none;"));
    auto* clearCacheBtn = new QPushButton(I18n::tr("Adatok törlése", "Clear browsing data"), cacheBox);
    clearCacheBtn->setStyleSheet(QStringLiteral("background-color: %1; color: %2; border-radius: 16px; padding: 6px 14px; font-weight: 600;").arg(pillBg, pillFg));
    connect(clearCacheBtn, &QPushButton::clicked, this, [this, menu]() { menu->close(); clearBrowsingData(); });
    cacheLayout->addWidget(cacheTitle);
    cacheLayout->addWidget(clearCacheBtn);
    cardLayout->addWidget(cacheBox);

    auto* headerAct = new QWidgetAction(menu);
    headerAct->setDefaultWidget(cardWidget);
    menu->addAction(headerAct);
    menu->addSeparator();

    QAction* wsHeader = menu->addAction(I18n::tr("Aktív munkaterületek", "Active workspaces"));
    wsHeader->setEnabled(false);

    for (const SidebarAppItem& item : m_sidebar->items()) {
        if (!item.enabled) continue;
        const bool isCurrent = (item.id == m_activeAppId);
        const QString label = isCurrent
            ? QStringLiteral("%1   (%2)").arg(item.title, I18n::tr("Jelenlegi", "Current"))
            : item.title;
        menu->addAction(label, this, [this, item]() {
            onAppActivated(item);
        });
    }

    menu->addAction(I18n::tr("+ Munkaterület hozzáadása", "+ Add workspace"), this, &MainWindow::onAddAppRequested);
    menu->addAction(I18n::tr("⚙ Munkaterületek és Beállítások", "⚙ Workspaces & Settings"), this, &MainWindow::onSettingsRequested);

    // 4. Boxed Card: Import from other browsers (matching profilemenu.png)
    auto* importWidget = new QWidget(menu);
    auto* importOuter = new QVBoxLayout(importWidget);
    importOuter->setContentsMargins(10, 4, 10, 4);
    auto* importBox = new QFrame(importWidget);
    importBox->setStyleSheet(QStringLiteral("QFrame { border: 1px solid %1; border-radius: 10px; }").arg(cardBorder));
    auto* importLayout = new QVBoxLayout(importBox);
    importLayout->setContentsMargins(12, 10, 12, 10);
    importLayout->setSpacing(8);
    auto* importLbl = new QLabel(I18n::tr("Adatok importálása más böngészőkből", "Import your data from other browsers"), importBox);
    importLbl->setWordWrap(true);
    importLbl->setAlignment(Qt::AlignCenter);
    importLbl->setStyleSheet(QStringLiteral("border: none;"));
    auto* importBtn = new QPushButton(I18n::tr("Importálás", "Import"), importBox);
    importBtn->setStyleSheet(QStringLiteral("background-color: %1; color: %2; border-radius: 16px; padding: 6px 14px; font-weight: 600;").arg(pillBg, pillFg));
    connect(importBtn, &QPushButton::clicked, this, [this, menu]() { menu->close(); importBookmarksFromBrowser(); });
    importLayout->addWidget(importLbl);
    importLayout->addWidget(importBtn);
    importOuter->addWidget(importBox);

    auto* importAct = new QWidgetAction(menu);
    importAct->setDefaultWidget(importWidget);
    menu->addAction(importAct);

    menu->addSeparator();
    QAction* profHeader = menu->addAction(I18n::tr("Profilváltás", "Switch profile"));
    profHeader->setEnabled(false);
    for (const UserProfileItem& p : profiles) {
        const bool isCurrent = (p.id == activeProfile.id);
        const QString label = isCurrent
            ? QStringLiteral("%1 %2   (%3)").arg(p.avatar, p.name, I18n::tr("Aktív", "Active"))
            : QStringLiteral("%1 %2").arg(p.avatar, p.name);
        menu->addAction(label, this, [this, id = p.id]() {
            switchUserProfile(id);
        });
    }
    menu->addAction(I18n::tr("+ Új profil létrehozása...", "+ Create new profile..."), this, &MainWindow::onAddUserProfileRequested);
    menu->addAction(I18n::tr("👤 Vendég (Privát fül)", "👤 Guest (Private Tab)"), this, &MainWindow::openPrivateTab);
}

void MainWindow::importBookmarksFromBrowser()
{
    const QString path = QFileDialog::getOpenFileName(
        this,
        I18n::tr("Könyvjelzők importálása (HTML / Chromium Bookmarks JSON)", "Import Bookmarks (HTML / Chromium Bookmarks JSON)"),
        QDir::homePath(),
        QStringLiteral("Bookmarks (*.html *.htm *.json Bookmarks);;All Files (*)")
    );
    if (path.isEmpty()) {
        return;
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return;
    }
    const QByteArray raw = file.readAll();
    QList<BookmarkItem> existing = BookmarkStore::loadBookmarks();
    int added = 0;

    // 1. Try Chromium Bookmarks JSON format
    const QJsonDocument doc = QJsonDocument::fromJson(raw);
    if (doc.isObject()) {
        std::function<void(const QJsonObject&, const QString&)> walkNode;
        walkNode = [&](const QJsonObject& node, const QString& folder) {
            const QString type = node.value(QStringLiteral("type")).toString();
            if (type == QLatin1String("url")) {
                const QUrl u(node.value(QStringLiteral("url")).toString());
                const QString name = node.value(QStringLiteral("name")).toString();
                if (u.isValid()) {
                    existing.append({name.isEmpty() ? u.toString() : name, u, folder});
                    added++;
                }
            } else {
                const QString subFolder = node.value(QStringLiteral("name")).toString(folder);
                const QJsonArray children = node.value(QStringLiteral("children")).toArray();
                for (const QJsonValue& c : children) {
                    walkNode(c.toObject(), subFolder);
                }
            }
        };
        const QJsonObject roots = doc.object().value(QStringLiteral("roots")).toObject();
        for (auto it = roots.begin(); it != roots.end(); ++it) {
            walkNode(it.value().toObject(), QString());
        }
    } else {
        // 2. Parse Netscape bookmarks.html (<A HREF="...">Title</A>)
        const QString html = QString::fromUtf8(raw);
        static const QRegularExpression re(QStringLiteral(R"(<a[^>]+href=["']([^"']+)["'][^>]*>([^<]*)</a>)"),
                                           QRegularExpression::CaseInsensitiveOption);
        auto it = re.globalMatch(html);
        while (it.hasNext()) {
            const auto m = it.next();
            const QUrl u(m.captured(1));
            const QString title = m.captured(2).trimmed();
            if (u.isValid() && (u.scheme() == QLatin1String("http") || u.scheme() == QLatin1String("https"))) {
                existing.append({title.isEmpty() ? u.toString() : title, u, QStringLiteral("Import")});
                added++;
            }
        }
    }

    if (added > 0) {
        BookmarkStore::saveBookmarks(existing);
        rebuildBookmarksBar();
        refreshBookmarksMenu();
        refreshUrlCompleter();
    }
    statusBar()->showMessage(
        I18n::tr("Importálva: %1 könyvjelző.", "Imported %1 bookmarks.").arg(added),
        4000
    );
}

void MainWindow::buildThreeDotMenu(QMenu* menu)
{
    menu->clear();

    // 1. Tabs & Windows (matching rightmenu.png)
    menu->addAction(QStringLiteral("🗖 ") + I18n::tr("Új lap", "New Tab"), QKeySequence(QStringLiteral("Ctrl+T")), this, [this]() {
        openNewTab(QUrl(m_settings.homepage), m_activeContainerId, m_activeAppId);
    });
    menu->addAction(QStringLiteral("🗔 ") + I18n::tr("Új ablak", "New Window"), QKeySequence(QStringLiteral("Ctrl+N")), this, []() {
        auto* win = new MainWindow();
        win->setAttribute(Qt::WA_DeleteOnClose);
        win->show();
    });
    menu->addAction(QStringLiteral("🕵 ") + I18n::tr("Új privát lap", "New Private Tab"), QKeySequence(QStringLiteral("Ctrl+Shift+N")), this, &MainWindow::openPrivateTab);
    menu->addAction(QStringLiteral("↺ ") + I18n::tr("Bezárt fül újranyitása", "Reopen Closed Tab"), QKeySequence(QStringLiteral("Ctrl+Shift+T")), this, &MainWindow::reopenLastClosedTab);
    menu->addSeparator();

    // 2. Active Profile Submenu
    const QList<UserProfileItem> profiles = AppConfigStore::loadUserProfiles();
    UserProfileItem activeProf{QStringLiteral("default"), I18n::tr("Alap profil", "Default Profile"), QStringLiteral("👤"), QStringLiteral("#0d47a1")};
    for (const UserProfileItem& p : profiles) {
        if (p.id == m_settings.activeProfileId) {
            activeProf = p;
            break;
        }
    }
    QMenu* profSub = menu->addMenu(QStringLiteral("👤 ") + activeProf.name);
    profSub->addAction(QStringLiteral("✎ ") + I18n::tr("Profil személyre szabása", "Customize profile"), this, &MainWindow::onEditActiveUserProfileRequested);
    profSub->addAction(QStringLiteral("✕ ") + I18n::tr("A profil bezárása", "Close profile"), this, [this]() {
        if (m_settings.activeProfileId != QLatin1String("default")) {
            switchUserProfile(QStringLiteral("default"));
        } else {
            close();
        }
    });
    profSub->addSeparator();
    QAction* otherProfHdr = profSub->addAction(I18n::tr("Egyéb profilok", "Other profiles"));
    otherProfHdr->setEnabled(false);
    for (const UserProfileItem& p : profiles) {
        if (p.id == activeProf.id) continue;
        profSub->addAction(p.name, this, [this, id = p.id]() { switchUserProfile(id); });
    }
    profSub->addAction(QStringLiteral("👤 ") + I18n::tr("Vendégprofil megnyitása", "Open Guest profile"), this, &MainWindow::openPrivateTab);
    profSub->addSeparator();
    profSub->addAction(I18n::tr("+ Új profil hozzáadása", "+ Add profile"), this, &MainWindow::onAddUserProfileRequested);
    profSub->addAction(I18n::tr("⚙ Profilok kezelése", "⚙ Manage profiles"), this, [this]() {
        QList<UserProfileItem> list = AppConfigStore::loadUserProfiles();
        QDialog dlg(this);
        dlg.setWindowTitle(I18n::tr("Profilok kezelése", "Manage Profiles"));
        dlg.setMinimumWidth(400);
        auto* layout = new QVBoxLayout(&dlg);
        auto* listW = new QListWidget(&dlg);
        auto refresh = [&]() {
            listW->clear();
            for (const UserProfileItem& p : list) {
                listW->addItem(QStringLiteral("%1 (%2)").arg(p.name, p.id));
            }
        };
        refresh();
        layout->addWidget(listW);
        auto* row = new QHBoxLayout();
        auto* addBtn = new QPushButton(I18n::tr("+ Új", "+ New"), &dlg);
        auto* delBtn = new QPushButton(I18n::tr("Törlés", "Delete"), &dlg);
        connect(addBtn, &QPushButton::clicked, &dlg, [&]() {
            dlg.accept();
            onAddUserProfileRequested();
        });
        connect(delBtn, &QPushButton::clicked, &dlg, [&]() {
            const int r = listW->currentRow();
            if (r < 0 || r >= list.size() || list.at(r).id == QLatin1String("default")) return;
            const QString removedId = list.at(r).id;
            list.removeAt(r);
            AppConfigStore::saveUserProfiles(list);
            if (m_settings.activeProfileId == removedId) {
                switchUserProfile(QStringLiteral("default"));
            }
            refresh();
        });
        row->addWidget(addBtn);
        row->addWidget(delBtn);
        row->addStretch(1);
        layout->addLayout(row);
        auto* closeBox = new QDialogButtonBox(QDialogButtonBox::Close, &dlg);
        connect(closeBox, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
        layout->addWidget(closeBox);
        dlg.exec();
    });
    menu->addSeparator();

    // 3. Core Browser Sections (matching rightmenu.png)
    menu->addAction(QStringLiteral("🔑 ") + I18n::tr("Jelszavak és automatikus kitöltés...", "Passwords and autofill..."), this, &MainWindow::onPasswordManagerRequested);

    QMenu* histSub = menu->addMenu(QStringLiteral("🕘 ") + I18n::tr("Előzmények", "History"));
    histSub->addAction(I18n::tr("Parancskereső / Összes...", "Command Palette / All..."), QKeySequence(QStringLiteral("Ctrl+K")), this, &MainWindow::openCommandPalette);
    histSub->addSeparator();
    const QList<HistoryItem> hist = BookmarkStore::loadHistory();
    const int maxHist = qMin(12, hist.size());
    for (int i = 0; i < maxHist; ++i) {
        const HistoryItem& h = hist.at(i);
        const QString lbl = h.title.size() > 36 ? h.title.left(34) + QStringLiteral("…") : h.title;
        histSub->addAction(lbl, this, [this, url = h.url]() {
            openNewTab(url, m_activeContainerId, m_activeAppId);
        });
    }
    if (maxHist == 0) {
        QAction* none = histSub->addAction(I18n::tr("(Üres)", "(Empty)"));
        none->setEnabled(false);
    }

    menu->addAction(QStringLiteral("⬇ ") + I18n::tr("Letöltések", "Downloads"), QKeySequence(QStringLiteral("Ctrl+J")), this, []() {
        PortablePaths::ensureDirectories();
        QDesktopServices::openUrl(QUrl::fromLocalFile(PortablePaths::downloadsDir()));
    });

    QMenu* bmSub = menu->addMenu(QStringLiteral("★ ") + I18n::tr("Könyvjelzők és listák", "Bookmarks and lists"));
    bmSub->addAction(I18n::tr("Lap hozzáadása a könyvjelzőkhöz", "Bookmark this tab"), QKeySequence(QStringLiteral("Ctrl+D")), this, &MainWindow::toggleBookmarkCurrentPage);
    bmSub->addAction(I18n::tr("Összes lap hozzáadása a könyvjelzőkhöz (Ctrl+Shift+D)", "Bookmark all tabs (Ctrl+Shift+D)"), this, &MainWindow::bookmarkAllTabs);
    bmSub->addSeparator();
    bmSub->addAction(I18n::tr("Könyvjelzősáv elrejtése / megjelenítése", "Show / Hide Bookmarks Bar"), QKeySequence(QStringLiteral("Ctrl+Shift+B")), this, &MainWindow::toggleBookmarksBar);
    bmSub->addAction(I18n::tr("Új könyvjelző-mappa...", "New Bookmark Folder..."), this, &MainWindow::onAddBookmarkFolderRequested);
    bmSub->addAction(I18n::tr("Könyvjelzők importálása...", "Import Bookmarks..."), this, &MainWindow::importBookmarksFromBrowser);
    bmSub->addSeparator();
    QMenu* readingSub = bmSub->addMenu(I18n::tr("Olvasólista", "Reading list"));
    readingSub->addAction(I18n::tr("Lap hozzáadása az olvasólistához", "Add tab to reading list"), this, [this]() {
        m_rightPanel->addCurrentToReadingList();
        statusBar()->showMessage(I18n::tr("Hozzáadva az olvasólistához.", "Added to reading list."), 2500);
    });
    readingSub->addAction(I18n::tr("Olvasólista megjelenítése", "Show reading list"), this, [this]() {
        m_rightPanel->showReadingListTab();
        if (!m_panelButton->isChecked()) {
            m_panelButton->click();
        }
    });
    bmSub->addSeparator();
    for (const BookmarkItem& bm : BookmarkStore::loadBookmarks()) {
        const QString lbl = bm.title.size() > 34 ? bm.title.left(32) + QStringLiteral("…") : bm.title;
        bmSub->addAction(lbl, this, [this, url = bm.url]() {
            openNewTab(url, m_activeContainerId, m_activeAppId);
        });
    }

    QMenu* extSub = menu->addMenu(QStringLiteral("🧩 ") + I18n::tr("Bővítmények", "Extensions"));
    extSub->addAction(I18n::tr("Bővítmények kezelése...", "Manage Extensions..."), this, &MainWindow::onExtensionsRequested);
    extSub->addAction(I18n::tr("UserScriptek újratöltése", "Reload UserScripts"), this, [this]() {
        m_profileManager->reloadUserScripts();
        statusBar()->showMessage(I18n::tr("UserScriptek újratöltve.", "UserScripts reloaded."), 3500);
    });
    extSub->addAction(I18n::tr("Bővítmények mappa megnyitása", "Open Extensions Folder"), this, []() {
        PortablePaths::ensureDirectories();
        QDesktopServices::openUrl(QUrl::fromLocalFile(PortablePaths::extensionsDir()));
    });

    menu->addAction(QStringLiteral("🗑 ") + I18n::tr("Böngészési adatok törlése...", "Clear browsing data..."), QKeySequence(QStringLiteral("Ctrl+Shift+Del")), this, &MainWindow::clearBrowsingData);
    menu->addSeparator();

    // 4. Inline Zoom Row
    auto* zoomWidget = new QWidget(menu);
    auto* zoomLayout = new QHBoxLayout(zoomWidget);
    zoomLayout->setContentsMargins(12, 4, 12, 4);
    zoomLayout->setSpacing(6);

    auto* zoomTitle = new QLabel(QStringLiteral("🔍 ") + I18n::tr("Nagyítás", "Zoom"), zoomWidget);
    auto* zoomOutBtn = new QToolButton(zoomWidget);
    zoomOutBtn->setText(QStringLiteral("−"));
    auto* zoomPctLbl = new QLabel(zoomWidget);
    auto updateZoomLabel = [this, zoomPctLbl]() {
        const int pct = currentWebView() ? qRound(currentWebView()->zoomFactor() * 100.0) : 100;
        zoomPctLbl->setText(QStringLiteral("%1%").arg(pct));
    };
    updateZoomLabel();

    auto* zoomInBtn = new QToolButton(zoomWidget);
    zoomInBtn->setText(QStringLiteral("+"));
    auto* fsBtn = new QToolButton(zoomWidget);
    fsBtn->setText(QStringLiteral("⛶"));
    fsBtn->setToolTip(I18n::tr("Teljes képernyő (F11)", "Full Screen (F11)"));

    connect(zoomOutBtn, &QToolButton::clicked, this, [this, updateZoomLabel]() {
        if (auto* v = currentWebView()) {
            v->setZoomFactor(qMax(0.25, v->zoomFactor() - 0.1));
            updateZoomLabel();
        }
    });
    connect(zoomInBtn, &QToolButton::clicked, this, [this, updateZoomLabel]() {
        if (auto* v = currentWebView()) {
            v->setZoomFactor(v->zoomFactor() + 0.1);
            updateZoomLabel();
        }
    });
    connect(fsBtn, &QToolButton::clicked, this, [this, menu]() {
        menu->close();
        toggleFullScreen();
    });

    zoomLayout->addWidget(zoomTitle);
    zoomLayout->addStretch(1);
    zoomLayout->addWidget(zoomOutBtn);
    zoomLayout->addWidget(zoomPctLbl);
    zoomLayout->addWidget(zoomInBtn);
    zoomLayout->addWidget(fsBtn);

    auto* zoomAct = new QWidgetAction(menu);
    zoomAct->setDefaultWidget(zoomWidget);
    menu->addAction(zoomAct);
    menu->addSeparator();

    // 5. Print, Find & Edit, Save & Share, More Tools (matching rightmenu.png)
    menu->addAction(QStringLiteral("🖨 ") + I18n::tr("Nyomtatás...", "Print..."), QKeySequence(QStringLiteral("Ctrl+P")), this, &MainWindow::printCurrentPage);

    QMenu* findEditSub = menu->addMenu(QStringLiteral("🔎 ") + I18n::tr("Keresés és szerkesztés", "Find and edit"));
    findEditSub->addAction(I18n::tr("Keresés az oldalon", "Find in Page"), QKeySequence(QStringLiteral("Ctrl+F")), this, &MainWindow::toggleFindBar);
    findEditSub->addAction(I18n::tr("Olvasómód", "Reader Mode"), this, &MainWindow::toggleReaderMode);
    findEditSub->addAction(I18n::tr("Oldal forráskódja (Ctrl+U)", "View Page Source (Ctrl+U)"), this, &MainWindow::viewPageSource);

    QMenu* saveShareSub = menu->addMenu(QStringLiteral("💾 ") + I18n::tr("Mentés és megosztás", "Save and share"));
    QAction* saveHdr = saveShareSub->addAction(I18n::tr("Mentés", "Save"));
    saveHdr->setEnabled(false);
    saveShareSub->addAction(I18n::tr("Oldal mentése másként... (Ctrl+S)", "Save page as... (Ctrl+S)"), this, &MainWindow::savePageAs);
    saveShareSub->addAction(I18n::tr("Képernyőmentés (Ctrl+Shift+S)", "Web Capture (Ctrl+Shift+S)"), this, &MainWindow::captureCurrentPage);
    saveShareSub->addAction(I18n::tr("Mentés PDF-ként...", "Save as PDF..."), this, &MainWindow::printCurrentPage);
    saveShareSub->addSeparator();
    QAction* shareHdr = saveShareSub->addAction(I18n::tr("Megosztás", "Share"));
    shareHdr->setEnabled(false);
    saveShareSub->addAction(I18n::tr("Link másolása", "Copy link"), this, [this]() {
        if (auto* v = currentWebView(); v && v->url().isValid()) {
            QUrl clean = v->url();
            clean.setFragment(QString());
            if (auto* cb = QGuiApplication::clipboard()) {
                cb->setText(clean.toString(QUrl::RemoveQuery));
            }
            statusBar()->showMessage(I18n::tr("Link vágólapra másolva.", "Link copied to clipboard."), 2500);
        }
    });
    saveShareSub->addAction(I18n::tr("QR-kód létrehozása", "Create QR code"), this, &MainWindow::showShareQrDialog);

    QMenu* moreToolsSub = menu->addMenu(QStringLiteral("🧰 ") + I18n::tr("További eszközök", "More tools"));
    moreToolsSub->addAction(I18n::tr("Ablak elnevezése...", "Name window..."), this, &MainWindow::renameWindow);
    moreToolsSub->addSeparator();
    moreToolsSub->addAction(I18n::tr("Feladatkezelő (Shift+Esc)", "Task Manager (Shift+Esc)"), this, &MainWindow::openTaskManager);
    moreToolsSub->addSeparator();
    moreToolsSub->addAction(I18n::tr("Fejlesztői eszközök (F12)", "Developer Tools (F12)"), this, &MainWindow::toggleDevTools);
    moreToolsSub->addAction(I18n::tr("Elem vizsgálata (Ctrl+Shift+I)", "Inspect Element (Ctrl+Shift+I)"), this, &MainWindow::inspectElement);
    moreToolsSub->addSeparator();
    moreToolsSub->addAction(I18n::tr("Teljes képernyő (F11)", "Full Screen (F11)"), this, &MainWindow::toggleFullScreen);
    moreToolsSub->addAction(I18n::tr("Kompakt mód", "Compact Mode"), QKeySequence(QStringLiteral("Ctrl+Shift+C")), this, &MainWindow::toggleCompactMode);
    moreToolsSub->addAction(I18n::tr("Függőleges fülek", "Vertical Tabs"), QKeySequence(QStringLiteral("Ctrl+Shift+V")), this, &MainWindow::toggleVerticalTabs);
    moreToolsSub->addAction(I18n::tr("Menüsáv elrejtése / mutatása", "Toggle Menu Bar"), QKeySequence(QStringLiteral("Ctrl+M")), this, &MainWindow::toggleMenuBar);
    moreToolsSub->addAction(I18n::tr("Sötét / Világos téma", "Toggle Dark / Light Theme"), this, &MainWindow::toggleTheme);
    menu->addSeparator();

    // 6. Footer (matching rightmenu.png)
    menu->addAction(I18n::tr("About BM::SafeBrowser()", "About BM::SafeBrowser()"), this, [this]() {
        QMessageBox::about(
            this,
            QStringLiteral("BM::SafeBrowser()"),
            QStringLiteral("BM::SafeBrowser() v%1 Portable").arg(QApplication::applicationVersion())
        );
    });
    menu->addAction(QStringLiteral("⚙ ") + I18n::tr("Beállítások", "Settings"), this, &MainWindow::onSettingsRequested);
    menu->addAction(QStringLiteral("🚪 ") + I18n::tr("Kilépés", "Exit"), QKeySequence(QStringLiteral("Ctrl+Q")), this, &QWidget::close);
}

void MainWindow::captureCurrentPage()
{
    auto* view = currentWebView();
    if (!view) {
        return;
    }

    const QPixmap snapshot = view->grab();
    if (auto* clipboard = QGuiApplication::clipboard()) {
        clipboard->setPixmap(snapshot);
    }

    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss"));
    const QString defaultCapture = QDir(PortablePaths::capturesDir()).filePath(QStringLiteral("capture_%1.png").arg(stamp));
    const QString savePath = QFileDialog::getSaveFileName(
        this,
        I18n::tr("Képernyőmentés mentése", "Save Screenshot"),
        defaultCapture,
        I18n::tr("PNG kép (*.png)", "PNG Image (*.png)")
    );
    if (!savePath.isEmpty()) {
        snapshot.save(savePath, "PNG");
        statusBar()->showMessage(I18n::tr("Képernyőmentés elmentve és vágólapra másolva: %1", "Screenshot saved and copied: %1").arg(savePath), 4000);
    } else {
        statusBar()->showMessage(I18n::tr("Képernyőmentés a vágólapra másolva.", "Screenshot copied to clipboard."), 3000);
    }
}

void MainWindow::onTabChanged(int tabBarIndex)
{
    if (QWebEngineView* prev = currentWebView()) {
        for (int i = 0; i < m_tabs.size(); ++i) {
            if (m_tabs.at(i).view == prev) {
                captureTabThumbnail(i);
                break;
            }
        }
    }

    if (tabBarIndex >= 0 && tabBarIndex < m_visibleTabIndices.size()) {
        QSignalBlocker barBlocker(m_tabBar);
        QSignalBlocker listBlocker(m_verticalTabsList);
        m_tabBar->setCurrentIndex(tabBarIndex);
        m_verticalTabsList->setCurrentRow(tabBarIndex);

        const int globalIdx = m_visibleTabIndices.at(tabBarIndex);
        wakeTab(globalIdx);
        QWebEngineView* view = m_tabs.at(globalIdx).view;
        m_tabStack->setCurrentWidget(view);
        m_urlBar->setText(view->url().toString());
        m_rightPanel->setCurrentUrl(view->url());
        syncSidebarState();
        if (auto* active = currentWebView(); active && active->url().toString() == QLatin1String("about:blank")) {
            applyBlankWallpaper(active);
        }
    }
}

quint64 MainWindow::readRendererMemoryMb(QWebEnginePage* page)
{
#ifdef Q_OS_LINUX
    if (page) {
        const qint64 pid = page->renderProcessPid();
        if (pid > 0) {
            QFile statm(QStringLiteral("/proc/%1/statm").arg(pid));
            if (statm.open(QIODevice::ReadOnly)) {
                const QList<QByteArray> parts = statm.readAll().trimmed().split(' ');
                if (parts.size() >= 2) {
                    bool ok = false;
                    const qulonglong residentPages = parts.at(1).toULongLong(&ok);
                    if (ok && residentPages > 0) {
                        const long pageSize = ::sysconf(_SC_PAGESIZE);
                        const quint64 bytes = residentPages * static_cast<quint64>(pageSize > 0 ? pageSize : 4096);
                        return qMax<quint64>(24, bytes / (1024ULL * 1024ULL));
                    }
                }
            }
        }
    }
#else
    Q_UNUSED(page);
#endif
    return 120;
}

QString MainWindow::formatRelativeAge(const QDateTime& utcTime)
{
    if (!utcTime.isValid()) {
        return QString();
    }
    const qint64 secs = qMax<qint64>(0, utcTime.secsTo(QDateTime::currentDateTimeUtc()));
    if (secs < 60) {
        return I18n::tr("%1 másodperce", "%1s ago").arg(secs);
    }
    const qint64 mins = secs / 60;
    if (mins < 60) {
        return I18n::tr("%1 perce", "%1m ago").arg(mins);
    }
    const qint64 hours = mins / 60;
    if (hours < 24) {
        return I18n::tr("%1 órája", "%1h ago").arg(hours);
    }
    return I18n::tr("%1 napja", "%1d ago").arg(hours / 24);
}

void MainWindow::captureTabThumbnail(int globalIndex)
{
    if (globalIndex < 0 || globalIndex >= m_tabs.size()) {
        return;
    }
    TabEntry& entry = m_tabs[globalIndex];
    if (!entry.view || entry.isSleeping || !entry.view->isVisible()) {
        return;
    }
    const QPixmap shot = entry.view->grab();
    if (!shot.isNull()) {
        entry.thumbnail = shot.scaled(320, 180, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    }
}

void MainWindow::sleepTabAt(int globalIndex)
{
    if (globalIndex < 0 || globalIndex >= m_tabs.size()) {
        return;
    }
    TabEntry& entry = m_tabs[globalIndex];
    if (entry.view == currentWebView() || entry.isSleeping || entry.isPinned) {
        return;
    }
    captureTabThumbnail(globalIndex);
    if (auto* page = entry.view ? entry.view->page() : nullptr) {
        const quint64 freedMb = readRendererMemoryMb(page);
        page->setLifecycleState(QWebEnginePage::LifecycleState::Discarded);
        entry.isSleeping = true;
        entry.savedMemoryMb = freedMb;
        m_savedMemoryMb += freedMb;

        const int barIdx = m_visibleTabIndices.indexOf(globalIndex);
        if (barIdx >= 0) {
            const QString label = formatTabLabel(entry);
            m_tabBar->setTabText(barIdx, label);
            m_tabBar->setTabToolTip(barIdx,
                QStringLiteral("Konténer: %1 (Alvó fül – %2 MB megtakarítva)").arg(entry.containerId).arg(freedMb));
            if (auto* item = m_verticalTabsList->item(barIdx)) {
                item->setText(label);
            }
        }
        syncSidebarState();
        if (auto* active = currentWebView(); active && active->url().toString() == QLatin1String("about:blank")) {
            applyBlankWallpaper(active);
        }
    }
}

void MainWindow::sleepInactiveTabs()
{
    const QDateTime now = QDateTime::currentDateTimeUtc();
    QWebEngineView* activeView = currentWebView();

    for (int i = 0; i < m_tabs.size(); ++i) {
        TabEntry& entry = m_tabs[i];
        if (entry.view == activeView || entry.isSleeping || entry.isPinned) {
            continue;
        }
        if (entry.lastActiveUtc.secsTo(now) >= m_sleepTimeoutMinutes * 60) {
            sleepTabAt(i);
        }
    }
}

void MainWindow::wakeTab(int globalIndex)
{
    if (globalIndex < 0 || globalIndex >= m_tabs.size()) {
        return;
    }
    TabEntry& entry = m_tabs[globalIndex];
    entry.lastActiveUtc = QDateTime::currentDateTimeUtc();
    if (entry.isSleeping) {
        if (auto* page = entry.view->page()) {
            page->setLifecycleState(QWebEnginePage::LifecycleState::Active);
        }
        if (entry.savedMemoryMb > 0) {
            m_savedMemoryMb = (m_savedMemoryMb >= entry.savedMemoryMb) ? (m_savedMemoryMb - entry.savedMemoryMb) : 0;
            entry.savedMemoryMb = 0;
        }
        entry.isSleeping = false;
        const int barIdx = m_visibleTabIndices.indexOf(globalIndex);
        if (barIdx >= 0) {
            const QString label = formatTabLabel(entry);
            m_tabBar->setTabText(barIdx, label);
            m_tabBar->setTabToolTip(barIdx, QStringLiteral("Konténer: %1 (Alt+Katt = Split View)").arg(entry.containerId));
            if (auto* item = m_verticalTabsList->item(barIdx)) {
                item->setText(label);
            }
        }
        syncSidebarState();
        if (auto* active = currentWebView(); active && active->url().toString() == QLatin1String("about:blank")) {
            applyBlankWallpaper(active);
        }
    }
}

QString MainWindow::formatTabLabel(const TabEntry& entry) const
{
    const QString shortTitle = entry.title.size() > 22
        ? entry.title.left(20) + QStringLiteral("…")
        : entry.title;
    QString prefix;
    if (entry.isPinned) prefix += QStringLiteral("📌 ");
    if (entry.isMuted) prefix += QStringLiteral("🔇 ");
    if (entry.isSleeping) prefix += QStringLiteral("💤 ");
    return prefix + shortTitle;
}

void MainWindow::onTabCloseRequested(int tabBarIndex)
{
    if (tabBarIndex < 0 || tabBarIndex >= m_visibleTabIndices.size()) {
        return;
    }
    if (m_visibleTabIndices.size() <= 1) {
        return;
    }

    const int globalIdx = m_visibleTabIndices.at(tabBarIndex);
    if (m_tabs.at(globalIdx).isPinned) {
        statusBar()->showMessage(I18n::tr("Rögzített fül nem zárható be (előbb oldd fel).", "Pinned tab cannot be closed (unpin first)."), 3000);
        return;
    }
    const TabEntry closed = m_tabs.at(globalIdx);
    if (closed.savedMemoryMb > 0) {
        m_savedMemoryMb = (m_savedMemoryMb >= closed.savedMemoryMb) ? (m_savedMemoryMb - closed.savedMemoryMb) : 0;
    }
    if (closed.view && closed.view->url().isValid() && closed.view->url().toString() != QLatin1String("about:blank")) {
        m_closedTabs.append({closed.view->url(), closed.containerId, closed.appId});
        if (m_closedTabs.size() > 25) {
            m_closedTabs.removeFirst();
        }
    }
    QWebEngineView* view = closed.view;
    m_tabs.removeAt(globalIdx);
    m_tabStack->removeWidget(view);
    view->deleteLater();

    rebuildTabBarForContainer(m_activeContainerId);
    syncSidebarState();
}

void MainWindow::onAppActivated(const SidebarAppItem& item)
{
    if (!ensureContainerUnlocked(item.containerId)) {
        m_sidebar->setActiveApp(m_activeAppId);
        return;
    }
    if (QWebEngineView* cur = currentWebView()) {
        for (int i = 0; i < m_tabs.size(); ++i) {
            if (m_tabs.at(i).view == cur) {
                captureTabThumbnail(i);
                break;
            }
        }
    }

    m_activeContainerId = item.containerId;
    m_activeAppId = item.id;
    m_sidebar->setActiveApp(item.id);

    // Focus existing tab in this container if one is already open (Sidekick/Wavebox behavior).
    for (const TabEntry& entry : m_tabs) {
        if (entry.containerId == item.containerId) {
            rebuildTabBarForContainer(item.containerId, entry.view);
            syncSidebarState();
            return;
        }
    }

    openNewTab(item.url, item.containerId, item.id);
}

void MainWindow::syncSidebarState()
{
    if (!m_sidebar) {
        return;
    }
    QSet<QString> runningIds;
    for (const PinnedAppItem& app : m_sidebar->pinnedApps()) {
        const QString appHost = app.url.host().toLower();
        for (const TabEntry& t : m_tabs) {
            if (t.containerId != app.containerId || t.isSleeping || !t.view) {
                continue;
            }
            const QString tabHost = t.view->url().host().toLower();
            if ((!appHost.isEmpty() && tabHost == appHost) || t.view->url() == app.url) {
                runningIds.insert(app.id);
                break;
            }
        }
    }
    m_sidebar->setRunningPinnedApps(runningIds);
    updateContainerPillVisual();
}

void MainWindow::updateContainerPillVisual()
{
    if (!m_containerPillButton || !m_sidebar) {
        return;
    }
    for (const SidebarAppItem& item : m_sidebar->items()) {
        if (item.containerId == m_activeContainerId) {
            m_containerPillButton->setText(item.title);
            const QString iconPath = AppSidebar::resolveIconPath(item.icon);
            const QIcon loaded = iconPath.isEmpty() ? QIcon() : QIcon(iconPath);
            m_containerPillButton->setIcon(loaded);
            return;
        }
    }
    m_containerPillButton->setText(m_activeContainerId);
    m_containerPillButton->setIcon(QIcon());
}

bool MainWindow::ensureContainerUnlocked(const QString& containerId)
{
    if (!m_lockedContainerPins.contains(containerId)) {
        return true;
    }
    bool ok = false;
    const QString entered = QInputDialog::getText(
        this,
        I18n::tr("Zárolt konténer", "Locked Container"),
        I18n::tr("Add meg a(z) '%1' konténer jelszavát:", "Enter password / PIN for '%1':").arg(containerId),
        QLineEdit::Password,
        QString(),
        &ok
    );
    if (!ok) {
        return false;
    }
    if (entered != m_lockedContainerPins.value(containerId)) {
        QMessageBox::warning(this, I18n::tr("Hibás jelszó", "Incorrect password"),
                             I18n::tr("A megadott jelszó nem egyezik.", "The entered password does not match."));
        return false;
    }
    return true;
}

void MainWindow::openUrlInSplitView(const QUrl& url, const QString& containerId)
{
    if (!m_splitView || !m_splitButton) {
        return;
    }
    auto* desiredProfile = m_profileManager->profileForContainer(containerId);
    if (m_splitView->page()->profile() != desiredProfile) {
        m_splitView->setPage(new BmWebPage(desiredProfile, [this](const QUrl& u) {
            handleInternalUrl(u);
        }, m_splitView));
    }
    m_splitView->setUrl(url);
    m_splitButton->setChecked(true);
    m_splitView->show();
    statusBar()->showMessage(I18n::tr("Megnyitva osztott nézetben: %1", "Opened in Split View: %1").arg(url.host()), 3000);
}

void MainWindow::closeDuplicateTabs()
{
    QSet<QString> seenUrls;
    QWebEngineView* active = currentWebView();
    int removed = 0;

    // First preserve active & pinned tabs
    for (const TabEntry& t : m_tabs) {
        if (t.containerId == m_activeContainerId && (t.view == active || t.isPinned) && t.view) {
            seenUrls.insert(t.view->url().toString());
        }
    }

    for (int i = m_tabs.size() - 1; i >= 0; --i) {
        const TabEntry& t = m_tabs.at(i);
        if (t.containerId != m_activeContainerId || t.view == active || t.isPinned || !t.view) {
            continue;
        }
        const QString u = t.view->url().toString();
        if (seenUrls.contains(u)) {
            if (t.savedMemoryMb > 0) {
                m_savedMemoryMb = (m_savedMemoryMb >= t.savedMemoryMb) ? (m_savedMemoryMb - t.savedMemoryMb) : 0;
            }
            QWebEngineView* v = t.view;
            m_tabs.removeAt(i);
            m_tabStack->removeWidget(v);
            v->deleteLater();
            removed++;
        } else {
            seenUrls.insert(u);
        }
    }

    rebuildTabBarForContainer(m_activeContainerId, active);
    syncSidebarState();
    statusBar()->showMessage(I18n::tr("%1 duplikált fül bezárva.", "Closed %1 duplicate tabs.").arg(removed), 3500);
}

void MainWindow::sortTabsByDomain()
{
    QWebEngineView* active = currentWebView();
    QList<TabEntry> activeContainerTabs;
    QList<TabEntry> otherTabs;
    for (const TabEntry& t : m_tabs) {
        if (t.containerId == m_activeContainerId) {
            activeContainerTabs.append(t);
        } else {
            otherTabs.append(t);
        }
    }
    std::stable_sort(activeContainerTabs.begin(), activeContainerTabs.end(), [](const TabEntry& a, const TabEntry& b) {
        if (a.isPinned != b.isPinned) return a.isPinned;
        const QString ha = a.view ? a.view->url().host().toLower() : QString();
        const QString hb = b.view ? b.view->url().host().toLower() : QString();
        return ha < hb;
    });
    m_tabs = activeContainerTabs + otherTabs;
    rebuildTabBarForContainer(m_activeContainerId, active);
    statusBar()->showMessage(I18n::tr("Fülek domain szerint rendezve.", "Tabs sorted by domain."), 3000);
}

void MainWindow::sleepContainerTabs(const QString& containerId)
{
    QWebEngineView* activeView = currentWebView();
    int slept = 0;
    for (int i = 0; i < m_tabs.size(); ++i) {
        if (m_tabs.at(i).containerId == containerId && m_tabs.at(i).view != activeView
            && !m_tabs.at(i).isPinned && !m_tabs.at(i).isSleeping) {
            sleepTabAt(i);
            slept++;
        }
    }
    statusBar()->showMessage(
        I18n::tr("%1 fül elaltatva (%2 MB megtakarítva).", "%1 tabs slept (%2 MB saved).")
            .arg(slept).arg(m_savedMemoryMb),
        4000
    );
}

void MainWindow::openTabSearchPopup()
{
    QList<TabHubOpenEntry> openList;
    QWebEngineView* activeView = currentWebView();
    for (int i = 0; i < m_tabs.size(); ++i) {
        const TabEntry& t = m_tabs.at(i);
        const QUrl u = t.view ? t.view->url() : QUrl();
        openList.append({
            i,
            t.title,
            u.toString(),
            u.host(),
            t.containerId,
            formatRelativeAge(t.lastActiveUtc),
            t.view ? t.view->icon() : QIcon(),
            t.view == activeView,
            t.isPinned,
            t.isMuted,
            t.isSleeping
        });
    }

    QList<TabHubClosedEntry> closedList;
    for (int i = 0; i < m_closedTabs.size(); ++i) {
        const ClosedTabEntry& c = m_closedTabs.at(i);
        closedList.append({
            i,
            c.url.host().isEmpty() ? c.url.toString() : c.url.host(),
            c.url.toString(),
            c.containerId
        });
    }

    TabSearchPopup popup(openList, closedList, m_verticalTabsMode, this);
    connect(&popup, &TabSearchPopup::focusTabRequested, this, [this](int globalIndex) {
        if (globalIndex < 0 || globalIndex >= m_tabs.size()) return;
        const TabEntry& t = m_tabs.at(globalIndex);
        if (!ensureContainerUnlocked(t.containerId)) return;
        m_activeContainerId = t.containerId;
        m_activeAppId = t.appId;
        m_sidebar->setActiveApp(t.appId);
        rebuildTabBarForContainer(t.containerId, t.view);
    });
    connect(&popup, &TabSearchPopup::closeTabRequested, this, [this](int globalIndex) {
        if (globalIndex < 0 || globalIndex >= m_tabs.size()) return;
        const int barIdx = m_visibleTabIndices.indexOf(globalIndex);
        if (barIdx >= 0) {
            onTabCloseRequested(barIdx);
            return;
        }
        // Closing a tab in a background container
        const TabEntry closed = m_tabs.at(globalIndex);
        if (closed.isPinned) return;
        if (closed.savedMemoryMb > 0) {
            m_savedMemoryMb = (m_savedMemoryMb >= closed.savedMemoryMb) ? (m_savedMemoryMb - closed.savedMemoryMb) : 0;
        }
        if (closed.view && closed.view->url().isValid() && closed.view->url().toString() != QLatin1String("about:blank")) {
            m_closedTabs.append({closed.view->url(), closed.containerId, closed.appId});
        }
        QWebEngineView* view = closed.view;
        m_tabs.removeAt(globalIndex);
        m_tabStack->removeWidget(view);
        view->deleteLater();
        rebuildTabBarForContainer(m_activeContainerId);
        syncSidebarState();
    });
    connect(&popup, &TabSearchPopup::reopenClosedRequested, this, [this](int closedIndex) {
        if (closedIndex < 0 || closedIndex >= m_closedTabs.size()) return;
        const ClosedTabEntry entry = m_closedTabs.takeAt(closedIndex);
        m_activeContainerId = entry.containerId;
        m_activeAppId = entry.appId;
        m_sidebar->setActiveApp(entry.appId);
        openNewTab(entry.url, entry.containerId, entry.appId);
    });
    connect(&popup, &TabSearchPopup::toggleVerticalTabsRequested, this, &MainWindow::toggleVerticalTabs);
    connect(&popup, &TabSearchPopup::closeDuplicateTabsRequested, this, &MainWindow::closeDuplicateTabs);
    connect(&popup, &TabSearchPopup::sortTabsByDomainRequested, this, &MainWindow::sortTabsByDomain);
    connect(&popup, &TabSearchPopup::sleepInactiveNowRequested, this, [this]() {
        sleepContainerTabs(m_activeContainerId);
    });

    if (m_tabActionsButton && m_tabActionsButton->isVisible()) {
        popup.setAnchorPoint(m_tabActionsButton->mapToGlobal(QPoint(0, m_tabActionsButton->height() + 4)));
    } else {
        popup.setAnchorPoint(mapToGlobal(QPoint(70, 50)));
    }
    popup.exec();
}

void MainWindow::showContainerPreview(const QString& containerId, const QPoint& anchorGlobal)
{
    ContainerPreviewData data;
    data.containerId = containerId;
    data.title = containerId;
    QString appIdForEdit;
    for (const SidebarAppItem& item : m_sidebar->items()) {
        if (item.containerId == containerId) {
            data.title = item.title;
            appIdForEdit = item.id;
            break;
        }
    }

    int audioTabs = 0;
    int mutedTabs = 0;
    for (int i = 0; i < m_tabs.size(); ++i) {
        const TabEntry& t = m_tabs.at(i);
        if (t.containerId != containerId) continue;
        audioTabs++;
        if (t.isMuted) mutedTabs++;
        if (t.view == currentWebView()) {
            captureTabThumbnail(i);
        }
        data.tabs.append({
            i,
            t.title,
            t.view ? t.view->icon() : QIcon(),
            t.thumbnail,
            t.isSleeping
        });
    }
    data.allMuted = (audioTabs > 0 && mutedTabs == audioTabs);

    for (const PinnedAppItem& app : m_sidebar->pinnedApps()) {
        if (app.containerId == containerId) {
            data.pinnedApps.append(app);
        }
    }

    SidebarPreviewPopup popup(this);
    connect(&popup, &SidebarPreviewPopup::focusTabRequested, this, [this](int globalIndex) {
        if (globalIndex < 0 || globalIndex >= m_tabs.size()) return;
        const TabEntry& t = m_tabs.at(globalIndex);
        if (!ensureContainerUnlocked(t.containerId)) return;
        m_activeContainerId = t.containerId;
        m_activeAppId = t.appId;
        m_sidebar->setActiveApp(t.appId);
        rebuildTabBarForContainer(t.containerId, t.view);
    });
    connect(&popup, &SidebarPreviewPopup::sleepContainerRequested, this, &MainWindow::sleepContainerTabs);
    connect(&popup, &SidebarPreviewPopup::toggleMuteContainerRequested, this, [this](const QString& cid) {
        bool anyUnmuted = false;
        for (const TabEntry& t : m_tabs) {
            if (t.containerId == cid && !t.isMuted) {
                anyUnmuted = true;
                break;
            }
        }
        for (TabEntry& t : m_tabs) {
            if (t.containerId == cid) {
                t.isMuted = anyUnmuted;
                if (t.view && t.view->page()) {
                    t.view->page()->setAudioMuted(m_globalDnd || t.isMuted);
                }
            }
        }
        rebuildTabBarForContainer(m_activeContainerId, currentWebView());
    });
    connect(&popup, &SidebarPreviewPopup::editContainerRequested, this, [this, appIdForEdit](const QString&) {
        for (const SidebarAppItem& item : m_sidebar->items()) {
            if (item.id == appIdForEdit) {
                QDialog dlg(this);
                dlg.setWindowTitle(I18n::tr("Konténer szerkesztése", "Edit Container"));
                auto* form = new QFormLayout(&dlg);
                auto* nameEdit = new QLineEdit(item.title, &dlg);
                auto* iconEdit = new QLineEdit(item.icon, &dlg);
                form->addRow(I18n::tr("Név:", "Name:"), nameEdit);
                form->addRow(I18n::tr("Ikon:", "Icon:"), iconEdit);
                auto* box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
                connect(box, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
                connect(box, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
                form->addRow(box);
                if (dlg.exec() == QDialog::Accepted && !nameEdit->text().trimmed().isEmpty()) {
                    m_sidebar->updateApp(item.id, nameEdit->text().trimmed(), iconEdit->text().trimmed());
                    AppConfigStore::saveApps(m_sidebar->items());
                    updateContainerPillVisual();
                }
                break;
            }
        }
    });
    connect(&popup, &SidebarPreviewPopup::newTabInContainerRequested, this, [this, appIdForEdit](const QString& cid) {
        if (!ensureContainerUnlocked(cid)) return;
        m_activeContainerId = cid;
        m_activeAppId = appIdForEdit;
        m_sidebar->setActiveApp(appIdForEdit);
        openNewTab(QUrl(m_settings.homepage), cid, appIdForEdit);
    });
    connect(&popup, &SidebarPreviewPopup::pinCurrentPageToContainerRequested, this, &MainWindow::onAddPinnedAppRequested);
    connect(&popup, &SidebarPreviewPopup::pinnedAppActivated, this, [this](const PinnedAppItem& app) {
        if (!ensureContainerUnlocked(app.containerId)) return;
        openNewTab(app.url, app.containerId, m_activeAppId);
    });

    popup.showForContainer(data, anchorGlobal);
    popup.exec();
}

void MainWindow::showPinnedAppPreview(const QString& pinnedId, const QPoint& anchorGlobal)
{
    PinnedAppItem found;
    bool okFound = false;
    for (const PinnedAppItem& p : m_sidebar->pinnedApps()) {
        if (p.id == pinnedId) {
            found = p;
            okFound = true;
            break;
        }
    }
    if (!okFound) {
        return;
    }

    PinnedAppPreviewData data;
    data.app = found;
    data.containers = m_sidebar->items();

    const QString appHost = found.url.host().toLower();
    for (const TabEntry& t : m_tabs) {
        if (t.containerId != found.containerId || !t.view) continue;
        const QString th = t.view->url().host().toLower();
        if ((!appHost.isEmpty() && th == appHost) || t.view->url() == found.url) {
            if (!t.isSleeping) data.isRunning = true;
            if (t.isMuted) data.isMuted = true;
        }
    }

    for (const HistoryItem& h : BookmarkStore::loadHistory()) {
        if (!appHost.isEmpty() && h.url.host().toLower() == appHost) {
            data.recentUrls.append({h.title, h.url});
            if (data.recentUrls.size() >= 4) break;
        }
    }

    SidebarPreviewPopup popup(this);
    connect(&popup, &SidebarPreviewPopup::pinnedAppActivated, this, [this](const PinnedAppItem& app) {
        openNewTab(app.url, app.containerId, m_activeAppId);
    });
    connect(&popup, &SidebarPreviewPopup::openPinnedAppInContainerRequested, this, [this](const PinnedAppItem& app, const QString& targetCid) {
        if (!ensureContainerUnlocked(targetCid)) return;
        m_activeContainerId = targetCid;
        for (const SidebarAppItem& s : m_sidebar->items()) {
            if (s.containerId == targetCid) {
                m_activeAppId = s.id;
                m_sidebar->setActiveApp(s.id);
                break;
            }
        }
        openNewTab(app.url, targetCid, m_activeAppId);
    });
    connect(&popup, &SidebarPreviewPopup::openRecentUrlRequested, this, [this](const QUrl& url, const QString& cid) {
        openNewTab(url, cid, m_activeAppId);
    });
    connect(&popup, &SidebarPreviewPopup::toggleMutePinnedAppRequested, this, [this](const PinnedAppItem& app) {
        const QString h = app.url.host().toLower();
        for (TabEntry& t : m_tabs) {
            if (t.containerId == app.containerId && t.view && t.view->url().host().toLower() == h) {
                t.isMuted = !t.isMuted;
                if (t.view->page()) t.view->page()->setAudioMuted(m_globalDnd || t.isMuted);
            }
        }
        rebuildTabBarForContainer(m_activeContainerId, currentWebView());
    });
    connect(&popup, &SidebarPreviewPopup::closePinnedAppTabsRequested, this, [this](const PinnedAppItem& app) {
        const QString h = app.url.host().toLower();
        QWebEngineView* cur = currentWebView();
        int affected = 0;
        for (int i = 0; i < m_tabs.size(); ++i) {
            const TabEntry& t = m_tabs.at(i);
            if (t.containerId == app.containerId && t.view && t.view->url().host().toLower() == h) {
                if (t.view != cur && !t.isPinned && !t.isSleeping) {
                    sleepTabAt(i);
                    affected++;
                }
            }
        }
        if (affected == 0) {
            // If currently focused, close if another tab exists in container
            for (int b = 0; b < m_visibleTabIndices.size(); ++b) {
                const int gi = m_visibleTabIndices.at(b);
                const TabEntry& t = m_tabs.at(gi);
                if (t.view && t.view->url().host().toLower() == h && m_visibleTabIndices.size() > 1 && !t.isPinned) {
                    onTabCloseRequested(b);
                    break;
                }
            }
        }
        syncSidebarState();
    });
    connect(&popup, &SidebarPreviewPopup::removePinnedAppRequested, this, [this](const QString& id) {
        QList<PinnedAppItem> remaining;
        for (const PinnedAppItem& p : m_sidebar->pinnedApps()) {
            if (p.id != id) remaining.append(p);
        }
        m_sidebar->setPinnedApps(remaining);
        AppConfigStore::savePinnedApps(remaining);
    });

    popup.showForPinnedApp(data, anchorGlobal);
    popup.exec();
}

void MainWindow::handleInternalUrl(const QUrl& url)
{
    const QString host = url.host().toLower();
    if (host == QLatin1String("search")) {
        openCommandPalette();
    } else if (host == QLatin1String("import")) {
        importBookmarksFromBrowser();
    } else if (host == QLatin1String("customize")) {
        onSettingsRequested();
    } else if (host == QLatin1String("containers")) {
        if (m_containerPillButton && m_containerPillButton->isVisible()) {
            showContainerPreview(m_activeContainerId,
                m_containerPillButton->mapToGlobal(QPoint(0, m_containerPillButton->height() + 4)));
        } else {
            openCommandPalette();
        }
    }
}

void MainWindow::onAddAppRequested()
{
    if (m_sidebar->items().size() >= AppSidebar::kMaxWorkspaces) {
        QMessageBox::information(
            this,
            I18n::tr("Munkaterületek", "Workspaces"),
            I18n::tr("Legfeljebb 5 munkaterület / alkalmazás rögzíthető az oldalsávon.", "Up to 5 workspaces / apps can be pinned on the sidebar.")
        );
        return;
    }

    QDialog dlg(this);
    dlg.setWindowTitle(I18n::tr("Új munkaterület / alkalmazás (max. 5)", "Add Workspace / App (max 5)"));
    dlg.setMinimumWidth(420);

    auto* form = new QFormLayout(&dlg);

    auto* presetCombo = new QComboBox(&dlg);
    presetCombo->addItem(I18n::tr("Egyéni munkaterület", "Custom workspace"), QStringLiteral("custom"));
    presetCombo->addItem(I18n::tr("💬 Közösségi", "💬 Social"), QStringLiteral("social"));
    presetCombo->addItem(I18n::tr("🎮 Játék / Szórakozás / Kikapcsolódás", "🎮 Gaming / Entertainment"), QStringLiteral("gaming"));

    auto* titleEdit = new QLineEdit(&dlg);
    titleEdit->setPlaceholderText(I18n::tr("pl. Közösségi", "e.g. Social"));
    auto* iconEdit = new QLineEdit(QStringLiteral("🌐"), &dlg);
    auto* urlEdit = new QLineEdit(m_settings.homepage, &dlg);
    auto* containerEdit = new QLineEdit(&dlg);
    containerEdit->setPlaceholderText(I18n::tr("Üresen automatikus izolált konténer", "Leave empty for auto isolated container"));

    QString chosenColor = QStringLiteral("#4ea1ff");
    connect(presetCombo, &QComboBox::currentIndexChanged, &dlg, [&](int) {
        const QString key = presetCombo->currentData().toString();
        if (key == QLatin1String("social")) {
            titleEdit->setText(I18n::tr("Közösségi", "Social"));
            iconEdit->setText(QStringLiteral("💬"));
            containerEdit->setText(QStringLiteral("social"));
            chosenColor = QStringLiteral("#a78bfa");
        } else if (key == QLatin1String("gaming")) {
            titleEdit->setText(I18n::tr("Szórakozás", "Entertainment"));
            iconEdit->setText(QStringLiteral("🎮"));
            containerEdit->setText(QStringLiteral("entertainment"));
            chosenColor = QStringLiteral("#f472b6");
        }
    });

    form->addRow(I18n::tr("Sablon:", "Preset:"), presetCombo);
    form->addRow(I18n::tr("Név:", "Name:"), titleEdit);
    form->addRow(I18n::tr("Ikon:", "Icon:"), iconEdit);
    form->addRow(QStringLiteral("URL:"), urlEdit);
    form->addRow(I18n::tr("Konténer ID:", "Container ID:"), containerEdit);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    form->addRow(buttons);

    if (dlg.exec() != QDialog::Accepted) {
        return;
    }

    const QUrl target = normalizeUrl(urlEdit->text());
    const QString title = titleEdit->text().trimmed().isEmpty()
        ? (target.host().isEmpty() ? I18n::tr("Új", "New") : target.host())
        : titleEdit->text().trimmed();
    const QString icon = iconEdit->text().trimmed();
    const QString uniqueSuffix = QUuid::createUuid().toString(QUuid::Id128).left(6);
    const QString id = QStringLiteral("app_%1").arg(uniqueSuffix);
    const QString containerId = containerEdit->text().trimmed().isEmpty()
        ? QStringLiteral("container_%1").arg(uniqueSuffix)
        : containerEdit->text().trimmed();

    SidebarAppItem item{id, title, target, containerId, QString(), chosenColor, icon, true};
    m_sidebar->addApp(item);
    AppConfigStore::saveApps(m_sidebar->items());
    onAppActivated(item);
}

void MainWindow::onAddPinnedAppRequested(const QString& containerId)
{
    QDialog dlg(this);
    dlg.setWindowTitle(I18n::tr("Alkalmazás rögzítése konténerhez", "Pin App to Container"));
    dlg.setMinimumWidth(480);

    auto* form = new QFormLayout(&dlg);
    auto* titleEdit = new QLineEdit(&dlg);
    titleEdit->setPlaceholderText(QStringLiteral("pl. Gmail / Slack"));
    auto* iconEdit = new QLineEdit(QStringLiteral("🌐"), &dlg);
    auto* urlEdit = new QLineEdit(QStringLiteral("https://"), &dlg);
    auto* useCurrentCheck = new QCheckBox(
        I18n::tr("Aktuális oldal és favicon mentése", "Save current page & favicon"),
        &dlg
    );

    QWebEngineView* activeView = currentWebView();
    const bool hasActivePage = activeView && activeView->url().isValid()
        && activeView->url().toString() != QLatin1String("about:blank");

    auto fillFromCurrent = [&]() {
        if (!hasActivePage) return;
        titleEdit->setText(activeView->title().isEmpty() ? activeView->url().host() : activeView->title());
        urlEdit->setText(activeView->url().toString());
    };

    if (hasActivePage) {
        useCurrentCheck->setChecked(true);
        fillFromCurrent();
    } else {
        useCurrentCheck->setEnabled(false);
    }

    auto* loadCurrentBtn = new QPushButton(I18n::tr("📄 Aktuális oldal betöltése", "📄 Load Current Page"), &dlg);
    loadCurrentBtn->setEnabled(hasActivePage);
    connect(loadCurrentBtn, &QPushButton::clicked, &dlg, fillFromCurrent);

    form->addRow(I18n::tr("Név:", "Name:"), titleEdit);
    form->addRow(I18n::tr("Ikon / Favicon:", "Icon / Favicon:"), iconEdit);
    form->addRow(QStringLiteral("URL:"), urlEdit);
    form->addRow(QString(), useCurrentCheck);
    form->addRow(QString(), loadCurrentBtn);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    form->addRow(buttons);

    if (dlg.exec() != QDialog::Accepted) {
        return;
    }

    const QUrl target = normalizeUrl(urlEdit->text());
    const QString title = titleEdit->text().trimmed().isEmpty() ? target.host() : titleEdit->text().trimmed();
    const QString id = QStringLiteral("pin_%1").arg(QUuid::createUuid().toString(QUuid::Id128).left(6));
    QString iconValue = iconEdit->text().trimmed();

    if (useCurrentCheck->isChecked() && hasActivePage && !activeView->icon().isNull()) {
        PortablePaths::ensureDirectories();
        const QString fileName = QStringLiteral("%1.png").arg(id);
        const QString fullPath = QDir(PortablePaths::faviconsDir()).filePath(fileName);
        if (activeView->icon().pixmap(32, 32).save(fullPath, "PNG")) {
            iconValue = fileName;
        }
    }

    PinnedAppItem app{id, title, target, containerId, iconValue};
    m_sidebar->addPinnedApp(app);
    AppConfigStore::savePinnedApps(m_sidebar->pinnedApps());
}

void MainWindow::onAddQuickAppRequested()
{
    QDialog dlg(this);
    dlg.setWindowTitle(I18n::tr("Gyorslink / alkalmazás (jobb oldalsáv)", "Quick Link / App (Right Dock)"));
    dlg.setMinimumWidth(480);

    auto* form = new QFormLayout(&dlg);
    auto* titleEdit = new QLineEdit(&dlg);
    titleEdit->setPlaceholderText(QStringLiteral("pl. DeepL / Notes"));
    auto* iconEdit = new QLineEdit(QStringLiteral("🔖"), &dlg);
    auto* urlEdit = new QLineEdit(QStringLiteral("https://"), &dlg);

    QWebEngineView* activeView = currentWebView();
    const bool hasActivePage = activeView && activeView->url().isValid()
        && activeView->url().toString() != QLatin1String("about:blank");
    if (hasActivePage) {
        titleEdit->setText(activeView->title().isEmpty() ? activeView->url().host() : activeView->title());
        urlEdit->setText(activeView->url().toString());
    }

    form->addRow(I18n::tr("Név:", "Name:"), titleEdit);
    form->addRow(I18n::tr("Ikon:", "Icon:"), iconEdit);
    form->addRow(QStringLiteral("URL:"), urlEdit);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    form->addRow(buttons);
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }
    const QUrl target = normalizeUrl(urlEdit->text());
    const QString title = titleEdit->text().trimmed().isEmpty() ? target.host() : titleEdit->text().trimmed();
    const QString id = QStringLiteral("qa_%1").arg(QUuid::createUuid().toString(QUuid::Id128).left(6));
    QuickAppItem app{id, title, target, iconEdit->text().trimmed()};
    m_rightQuickDock->addQuickApp(app);
    AppConfigStore::saveQuickApps(m_rightQuickDock->quickApps());
}

void MainWindow::onSettingsRequested()
{
    QDialog dlg(this);
    dlg.setWindowTitle(I18n::tr("Beállítások", "Settings"));
    dlg.setMinimumWidth(480);

    auto* form = new QFormLayout(&dlg);

    auto* homepageEdit = new QLineEdit(m_settings.homepage, &dlg);
    homepageEdit->setPlaceholderText(QStringLiteral("about:blank"));

    auto* searchEdit = new QLineEdit(m_settings.searchEngineTemplate, &dlg);
    searchEdit->setPlaceholderText(QStringLiteral("https://duckduckgo.com/?q=%1"));

    auto* sleepSpin = new QSpinBox(&dlg);
    sleepSpin->setRange(0, 240);
    sleepSpin->setValue(m_settings.sleepTimeoutMinutes);
    sleepSpin->setSuffix(I18n::tr(" perc (0 = kikapcsolva)", " min (0 = disabled)"));

    auto* shieldCheck = new QCheckBox(I18n::tr("Reklám- és nyomkövető-blokkoló aktív", "Ad & tracker blocker enabled"), &dlg);
    shieldCheck->setChecked(m_settings.shieldEnabled);

    auto* menuBarCheck = new QCheckBox(I18n::tr("Menüsáv megjelenítése (Ctrl+M)", "Show Menu Bar (Ctrl+M)"), &dlg);
    menuBarCheck->setChecked(m_settings.showMenuBar);

    auto* speedDialCheck = new QCheckBox(I18n::tr("Speed Dial az üres oldalon (about:blank)", "Show Speed Dial on blank page"), &dlg);
    speedDialCheck->setChecked(m_settings.showSpeedDial);

    auto* langCombo = new QComboBox(&dlg);
    langCombo->addItem(QStringLiteral("Magyar"), QStringLiteral("hu"));
    langCombo->addItem(QStringLiteral("English"), QStringLiteral("en"));
    langCombo->setCurrentIndex(m_settings.language == QLatin1String("en") ? 1 : 0);

    auto* themeCombo = new QComboBox(&dlg);
    themeCombo->addItem(I18n::tr("Sötét", "Dark"), QStringLiteral("dark"));
    themeCombo->addItem(I18n::tr("Világos", "Light"), QStringLiteral("light"));
    themeCombo->setCurrentIndex(Theme::isLight(m_settings.theme) ? 1 : 0);

    auto* sessionCombo = new QComboBox(&dlg);
    sessionCombo->addItem(I18n::tr("Kérdezzen rá induláskor", "Ask on startup"), QStringLiteral("ask"));
    sessionCombo->addItem(I18n::tr("Mindig folytassa", "Always restore"), QStringLiteral("always"));
    sessionCombo->addItem(I18n::tr("Mindig tiszta indulás", "Never restore"), QStringLiteral("never"));
    if (m_settings.sessionRestoreMode == QLatin1String("always")) {
        sessionCombo->setCurrentIndex(1);
    } else if (m_settings.sessionRestoreMode == QLatin1String("never")) {
        sessionCombo->setCurrentIndex(2);
    } else {
        sessionCombo->setCurrentIndex(0);
    }

    auto* rightDockCombo = new QComboBox(&dlg);
    rightDockCombo->addItem(I18n::tr("Mindig látszik", "Always visible"), QStringLiteral("always"));
    rightDockCombo->addItem(I18n::tr("Egérre megjelenik", "Show on hover"), QStringLiteral("hover"));
    rightDockCombo->addItem(I18n::tr("Sosem", "Never"), QStringLiteral("never"));
    if (m_settings.rightDockMode == QLatin1String("hover")) {
        rightDockCombo->setCurrentIndex(1);
    } else if (m_settings.rightDockMode == QLatin1String("never")) {
        rightDockCombo->setCurrentIndex(2);
    } else {
        rightDockCombo->setCurrentIndex(0);
    }

    auto* wallpaperRow = new QHBoxLayout();
    auto* wallpaperEdit = new QLineEdit(m_settings.wallpaperPath, &dlg);
    wallpaperEdit->setPlaceholderText(I18n::tr("Üresen: automatikus a wallpapers/ mappából", "Empty: auto from wallpapers/ folder"));
    auto* browseWpBtn = new QPushButton(I18n::tr("Tallózás...", "Browse..."), &dlg);
    connect(browseWpBtn, &QPushButton::clicked, &dlg, [&dlg, wallpaperEdit]() {
        const QString chosen = QFileDialog::getOpenFileName(
            &dlg,
            I18n::tr("Háttérkép kiválasztása (about:blank)", "Choose Wallpaper (about:blank)"),
            PortablePaths::wallpapersDir(),
            I18n::tr("Képek (*.png *.jpg *.jpeg *.webp *.svg)", "Images (*.png *.jpg *.jpeg *.webp *.svg)")
        );
        if (!chosen.isEmpty()) {
            wallpaperEdit->setText(chosen);
        }
    });
    wallpaperRow->addWidget(wallpaperEdit, 1);
    wallpaperRow->addWidget(browseWpBtn);

    auto* pathsLabel = new QLabel(
        I18n::tr("Adatok: %1\nBetűtípusok: %2\nKiterjesztések: %3\nHáttérképek: %4",
                 "Data: %1\nFonts: %2\nExtensions: %3\nWallpapers: %4")
            .arg(PortablePaths::dataDir(), PortablePaths::fontsDir(), PortablePaths::extensionsDir(), PortablePaths::wallpapersDir()),
        &dlg
    );
    pathsLabel->setWordWrap(true);
    pathsLabel->setStyleSheet(QStringLiteral("color: #8fa1b3; font-size: 13px;"));

    form->addRow(I18n::tr("Kezdőlap / Új fül:", "Homepage / New Tab:"), homepageEdit);
    form->addRow(I18n::tr("Keresőmotor (%1):", "Search engine (%1):"), searchEdit);
    form->addRow(I18n::tr("Fülek altatása:", "Sleep tabs:"), sleepSpin);
    form->addRow(I18n::tr("Adatvédelem:", "Privacy:"), shieldCheck);
    form->addRow(I18n::tr("Felület:", "Interface:"), menuBarCheck);
    form->addRow(QString(), speedDialCheck);
    form->addRow(I18n::tr("Nyelv:", "Language:"), langCombo);
    form->addRow(I18n::tr("Téma:", "Theme:"), themeCombo);
    form->addRow(I18n::tr("Munkamenet:", "Session:"), sessionCombo);
    form->addRow(I18n::tr("Jobb oldalsáv:", "Right Dock:"), rightDockCombo);
    form->addRow(I18n::tr("Háttérkép (about:blank):", "Wallpaper (about:blank):"), wallpaperRow);
    form->addRow(I18n::tr("Portable mappák:", "Portable folders:"), pathsLabel);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    form->addRow(buttons);

    if (dlg.exec() != QDialog::Accepted) {
        return;
    }

    m_settings.homepage = homepageEdit->text().trimmed().isEmpty()
        ? QStringLiteral("about:blank")
        : homepageEdit->text().trimmed();
    m_settings.searchEngineTemplate = searchEdit->text().trimmed().isEmpty()
        ? QStringLiteral("https://duckduckgo.com/?q=%1")
        : searchEdit->text().trimmed();
    m_settings.wallpaperPath = wallpaperEdit->text().trimmed();
    const QString newLang = langCombo->currentData().toString();
    const bool langChanged = (newLang != m_settings.language);
    m_settings.language = newLang;
    m_settings.theme = themeCombo->currentData().toString();
    m_settings.sessionRestoreMode = sessionCombo->currentData().toString();
    m_settings.rightDockMode = rightDockCombo->currentData().toString();
    m_settings.sleepTimeoutMinutes = sleepSpin->value();
    m_settings.shieldEnabled = shieldCheck->isChecked();
    m_settings.showMenuBar = menuBarCheck->isChecked();
    m_settings.showSpeedDial = speedDialCheck->isChecked();
    m_settings.save();

    I18n::setLanguage(m_settings.language);
    Theme::apply(qApp, m_settings.theme);
    m_rightQuickDock->setDisplayMode(m_settings.rightDockMode);
    m_sleepTimeoutMinutes = m_settings.sleepTimeoutMinutes;
    m_shieldButton->setChecked(m_settings.shieldEnabled);
    menuBar()->setVisible(m_settings.showMenuBar);
    if (auto* view = currentWebView(); view && view->url().toString() == QLatin1String("about:blank")) {
        applyBlankWallpaper(view);
    }
    if (langChanged) {
        statusBar()->showMessage(
            I18n::tr("Nyelv elmentve. Újraindítás után minden menü frissül.", "Language saved. Restart to refresh all menus."),
            5000
        );
    }
}

void MainWindow::openCommandPalette()
{
    QList<PaletteAction> actions;

    // 1. Shortcuts (Sidekick style with right-aligned keycaps)
    const QString catShortcuts = I18n::tr("Gyorsbillentyűk", "Shortcuts");
    actions.append({I18n::tr("Fókusz mód be / ki", "Enter / exit Focus Mode"), catShortcuts, QStringLiteral("Ctrl+Shift+F"), QString(), [this]() { toggleFocusMode(); }});
    actions.append({I18n::tr("Keresés a lapokon (Fülközpont)", "Open Tab Search Hub"), catShortcuts, QStringLiteral("Ctrl+Shift+A"), QString(), [this]() { openTabSearchPopup(); }});
    actions.append({I18n::tr("Osztott nézet be / ki", "Toggle Split-View"), catShortcuts, QStringLiteral("Alt+Click"), I18n::tr("Alt + Kattintás bármelyik fülre vagy appra", "Alt + Click on any tab or app"), [this]() { m_splitButton->click(); }});
    actions.append({I18n::tr("Aktuális fül bezárása", "Close current tab"), catShortcuts, QStringLiteral("Ctrl+W"), QString(), [this]() {
        if (m_tabBar && m_tabBar->currentIndex() >= 0) onTabCloseRequested(m_tabBar->currentIndex());
    }});
    actions.append({I18n::tr("Bezárt fül újranyitása", "Reopen closed tab"), catShortcuts, QStringLiteral("Ctrl+Shift+T"), QString(), [this]() { reopenLastClosedTab(); }});
    actions.append({I18n::tr("Fül némítása / hang vissza", "Mute / unmute tab"), catShortcuts, QStringLiteral("Ctrl+Shift+M"), QString(), [this]() { toggleMuteCurrentTab(); }});
    actions.append({I18n::tr("Kompakt / Zen mód", "Compact / Zen Mode"), catShortcuts, QStringLiteral("Ctrl+Shift+C"), QString(), [this]() { toggleCompactMode(); }});
    actions.append({I18n::tr("Függőleges fülek", "Vertical Tabs"), catShortcuts, QStringLiteral("Ctrl+Shift+V"), QString(), [this]() { toggleVerticalTabs(); }});
    actions.append({I18n::tr("Fejlesztői eszközök", "Developer Tools"), catShortcuts, QStringLiteral("F12"), QString(), [this]() { toggleDevTools(); }});
    actions.append({I18n::tr("Elem vizsgálata", "Inspect Element"), catShortcuts, QStringLiteral("Ctrl+Shift+I"), QString(), [this]() { inspectElement(); }});
    actions.append({I18n::tr("Oldal forráskódja", "View Page Source"), catShortcuts, QStringLiteral("Ctrl+U"), QString(), [this]() { viewPageSource(); }});
    actions.append({I18n::tr("Képernyőmentés", "Web Capture"), catShortcuts, QStringLiteral("Ctrl+Shift+S"), QString(), [this]() { captureCurrentPage(); }});
    actions.append({I18n::tr("Feladatkezelő", "Task Manager"), catShortcuts, QStringLiteral("Shift+Esc"), QString(), [this]() { openTaskManager(); }});

    // 2. Open Tabs
    const QString catTabs = I18n::tr("Megnyitott fülek", "Open Tabs");
    for (int i = 0; i < m_tabs.size(); ++i) {
        const TabEntry& t = m_tabs.at(i);
        const QString uStr = t.view ? t.view->url().toString() : QString();
        const QString sub = QStringLiteral("[%1]%2 — %3")
            .arg(t.containerId, t.isSleeping ? I18n::tr(" (Alszik)", " (Sleeping)") : QString(), uStr);
        actions.append({
            t.title,
            catTabs,
            QString(),
            sub,
            [this, view = t.view, cid = t.containerId, aid = t.appId]() {
                if (!ensureContainerUnlocked(cid)) return;
                m_activeContainerId = cid;
                m_activeAppId = aid;
                m_sidebar->setActiveApp(aid);
                rebuildTabBarForContainer(cid, view);
            }
        });
    }

    // 3. Workspaces & Pinned Apps
    const QString catApps = I18n::tr("Konténerek és Alkalmazások", "Containers & Apps");
    for (const SidebarAppItem& item : m_sidebar->items()) {
        actions.append({
            item.title,
            catApps,
            QStringLiteral("Ctrl+Click"),
            QStringLiteral("Konténer: %1").arg(item.containerId),
            [this, item]() { onAppActivated(item); }
        });
    }
    for (const PinnedAppItem& app : m_sidebar->pinnedApps()) {
        actions.append({
            QStringLiteral("📌 %1").arg(app.title),
            catApps,
            QStringLiteral("Alt+Click"),
            QStringLiteral("%1 (%2)").arg(app.url.toString(), app.containerId),
            [this, app]() {
                if (!ensureContainerUnlocked(app.containerId)) return;
                openNewTab(app.url, app.containerId, m_activeAppId);
            }
        });
    }

    // 4. Bookmarks
    const QString catBookmarks = I18n::tr("Könyvjelzők", "Bookmarks");
    for (const BookmarkItem& bm : BookmarkStore::loadBookmarks()) {
        actions.append({
            bm.title,
            catBookmarks,
            QString(),
            bm.url.toString(),
            [this, url = bm.url]() {
                openNewTab(url, m_activeContainerId, m_activeAppId);
            }
        });
    }

    // 5. Recent History
    const QString catHistory = I18n::tr("Előzmények", "History");
    const QList<HistoryItem> hist = BookmarkStore::loadHistory();
    const int maxHist = qMin(20, hist.size());
    for (int i = 0; i < maxHist; ++i) {
        const HistoryItem& h = hist.at(i);
        actions.append({
            h.title,
            catHistory,
            QString(),
            h.url.toString(),
            [this, url = h.url]() {
                openNewTab(url, m_activeContainerId, m_activeAppId);
            }
        });
    }

    // 6. Browser Commands
    const QString catCmds = I18n::tr("Parancsok", "Commands");
    actions.append({I18n::tr("Új fül", "New Tab"), catCmds, QStringLiteral("Ctrl+T"), QString(), [this]() {
        openNewTab(QUrl(m_settings.homepage), m_activeContainerId, m_activeAppId);
    }});
    actions.append({I18n::tr("Új privát fül", "New Private Tab"), catCmds, QStringLiteral("Ctrl+Shift+N"), QString(), [this]() { openPrivateTab(); }});
    actions.append({I18n::tr("Duplikált fülek bezárása", "Close duplicate tabs"), catCmds, QString(), QString(), [this]() { closeDuplicateTabs(); }});
    actions.append({I18n::tr("Fülek rendezése domain szerint", "Sort tabs by domain"), catCmds, QString(), QString(), [this]() { sortTabsByDomain(); }});
    actions.append({I18n::tr("Konténer inaktív füleinek altatása", "Sleep inactive container tabs"), catCmds, QString(), QString(), [this]() { sleepContainerTabs(m_activeContainerId); }});
    actions.append({I18n::tr("Könyvjelzők importálása böngészőből...", "Import bookmarks & history..."), catCmds, QString(), QString(), [this]() { importBookmarksFromBrowser(); }});
    actions.append({I18n::tr("Oldalsó panel", "Side Panel"), catCmds, QString(), QString(), [this]() { m_panelButton->click(); }});
    actions.append({I18n::tr("Sötét / Világos téma váltása", "Toggle Dark / Light Theme"), catCmds, QString(), QString(), [this]() { toggleTheme(); }});
    actions.append({I18n::tr("Könyvjelző mentése/törlése", "Toggle Bookmark"), catCmds, QStringLiteral("Ctrl+D"), QString(), [this]() { toggleBookmarkCurrentPage(); }});
    actions.append({I18n::tr("Új könyvjelző-mappa", "New Bookmark Folder"), catCmds, QString(), QString(), [this]() { onAddBookmarkFolderRequested(); }});
    actions.append({I18n::tr("Könyvjelzősáv elrejtése/mutatása", "Toggle Bookmarks Bar"), catCmds, QStringLiteral("Ctrl+Shift+B"), QString(), [this]() { toggleBookmarksBar(); }});
    actions.append({I18n::tr("Jelszókezelő", "Password Manager"), catCmds, QString(), QString(), [this]() { onPasswordManagerRequested(); }});
    actions.append({I18n::tr("Bővítmények", "Extensions"), catCmds, QString(), QString(), [this]() { onExtensionsRequested(); }});
    actions.append({I18n::tr("Beállítások és megjelenés testreszabása", "Settings & Customize"), catCmds, QString(), QString(), [this]() { onSettingsRequested(); }});

    CommandPaletteDialog dlg(actions, QString(), this);
    dlg.exec();
}

void MainWindow::toggleBookmarkCurrentPage()
{
    auto* view = currentWebView();
    if (!view || !view->url().isValid() || view->url().toString() == QLatin1String("about:blank")) {
        return;
    }

    QList<BookmarkItem> items = BookmarkStore::loadBookmarks();
    const QUrl url = view->url();
    for (int i = 0; i < items.size(); ++i) {
        if (items.at(i).url == url) {
            items.removeAt(i);
            BookmarkStore::saveBookmarks(items);
            refreshBookmarksMenu();
            rebuildBookmarksBar();
            refreshUrlCompleter();
            statusBar()->showMessage(I18n::tr("Könyvjelző eltávolítva.", "Bookmark removed."), 2500);
            return;
        }
    }

    QString targetFolder;
    const QStringList folders = BookmarkStore::loadFolders();
    if (!folders.isEmpty()) {
        QDialog dlg(this);
        dlg.setWindowTitle(I18n::tr("Könyvjelző mentése", "Save Bookmark"));
        dlg.setMinimumWidth(400);
        auto* form = new QFormLayout(&dlg);
        auto* titleEdit = new QLineEdit(view->title().isEmpty() ? url.toString() : view->title(), &dlg);
        auto* folderCombo = new QComboBox(&dlg);
        folderCombo->addItem(I18n::tr("(Könyvjelzősáv gyökér)", "(Bookmarks Bar Root)"), QString());
        for (const QString& f : folders) {
            folderCombo->addItem(QStringLiteral("📁 ") + f, f);
        }
        form->addRow(I18n::tr("Név:", "Name:"), titleEdit);
        form->addRow(I18n::tr("Mappa:", "Folder:"), folderCombo);
        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
        connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
        form->addRow(buttons);
        if (dlg.exec() != QDialog::Accepted) {
            return;
        }
        targetFolder = folderCombo->currentData().toString();
        const QString customTitle = titleEdit->text().trimmed();
        items.prepend({customTitle.isEmpty() ? url.toString() : customTitle, url, targetFolder});
    } else {
        items.prepend({view->title().isEmpty() ? url.toString() : view->title(), url, QString()});
    }

    BookmarkStore::saveBookmarks(items);
    refreshBookmarksMenu();
    rebuildBookmarksBar();
    refreshUrlCompleter();
    statusBar()->showMessage(I18n::tr("Könyvjelző elmentve.", "Bookmark saved."), 2500);
}

void MainWindow::onAddBookmarkFolderRequested()
{
    QDialog dlg(this);
    dlg.setWindowTitle(I18n::tr("Új könyvjelző-mappa", "New Bookmark Folder"));
    dlg.setMinimumWidth(360);
    auto* form = new QFormLayout(&dlg);
    auto* nameEdit = new QLineEdit(&dlg);
    nameEdit->setPlaceholderText(I18n::tr("pl. Munka / Hírek", "e.g. Work / News"));
    form->addRow(I18n::tr("Mappa neve:", "Folder name:"), nameEdit);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    form->addRow(buttons);
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }

    const QString name = nameEdit->text().trimmed();
    if (name.isEmpty()) {
        return;
    }
    QStringList folders = BookmarkStore::loadFolders();
    if (!folders.contains(name)) {
        folders.append(name);
        BookmarkStore::saveFolders(folders);
        rebuildBookmarksBar();
        refreshBookmarksMenu();
    }
}

void MainWindow::rebuildBookmarksBar()
{
    if (!m_bookmarksBarLayout) {
        return;
    }
    while (QLayoutItem* item = m_bookmarksBarLayout->takeAt(0)) {
        if (QWidget* w = item->widget()) {
            w->deleteLater();
        }
        delete item;
    }

    const QStringList folders = BookmarkStore::loadFolders();
    const QList<BookmarkItem> bookmarks = BookmarkStore::loadBookmarks();

    // 1. Folders with dropdown menus
    for (const QString& folder : folders) {
        auto* folderBtn = new QToolButton(m_bookmarksBarWidget);
        folderBtn->setObjectName(QStringLiteral("NavButton"));
        folderBtn->setText(QStringLiteral("📁 ") + folder);
        folderBtn->setPopupMode(QToolButton::InstantPopup);
        auto* menu = new QMenu(folderBtn);

        bool hasItems = false;
        for (const BookmarkItem& bm : bookmarks) {
            if (bm.folder != folder) continue;
            hasItems = true;
            const QString label = bm.title.size() > 34 ? bm.title.left(32) + QStringLiteral("…") : bm.title;
            menu->addAction(label, this, [this, url = bm.url]() {
                if (auto* v = currentWebView()) v->setUrl(url);
            });
        }
        if (!hasItems) {
            QAction* emptyAct = menu->addAction(I18n::tr("(Üres mappa)", "(Empty folder)"));
            emptyAct->setEnabled(false);
        }
        menu->addSeparator();
        menu->addAction(I18n::tr("Aktuális oldal mentése ide", "Save Current Page Here"), this, [this, folder]() {
            auto* view = currentWebView();
            if (!view || !view->url().isValid() || view->url().toString() == QLatin1String("about:blank")) return;
            QList<BookmarkItem> list = BookmarkStore::loadBookmarks();
            list.prepend({view->title().isEmpty() ? view->url().toString() : view->title(), view->url(), folder});
            BookmarkStore::saveBookmarks(list);
            rebuildBookmarksBar();
            refreshBookmarksMenu();
            refreshUrlCompleter();
        });
        menu->addAction(I18n::tr("Mappa törlése", "Delete Folder"), this, [this, folder]() {
            QStringList f = BookmarkStore::loadFolders();
            f.removeAll(folder);
            BookmarkStore::saveFolders(f);
            QList<BookmarkItem> list = BookmarkStore::loadBookmarks();
            for (BookmarkItem& bm : list) {
                if (bm.folder == folder) bm.folder.clear();
            }
            BookmarkStore::saveBookmarks(list);
            rebuildBookmarksBar();
            refreshBookmarksMenu();
        });

        folderBtn->setMenu(menu);
        m_bookmarksBarLayout->addWidget(folderBtn);
    }

    // 2. Root bookmarks
    for (const BookmarkItem& bm : bookmarks) {
        if (!bm.folder.isEmpty()) continue;
        auto* bmBtn = new QToolButton(m_bookmarksBarWidget);
        bmBtn->setObjectName(QStringLiteral("NavButton"));
        const QString label = bm.title.size() > 22 ? bm.title.left(20) + QStringLiteral("…") : bm.title;
        bmBtn->setText(QStringLiteral("★ ") + label);
        bmBtn->setToolTip(bm.url.toString());
        bmBtn->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(bmBtn, &QToolButton::clicked, this, [this, url = bm.url]() {
            if (auto* v = currentWebView()) v->setUrl(url);
        });
        connect(bmBtn, &QToolButton::customContextMenuRequested, this, [this, bmBtn, url = bm.url](const QPoint& pos) {
            QMenu menu(this);
            QAction* newTabAct = menu.addAction(I18n::tr("Megnyitás új fülön", "Open in New Tab"));
            QAction* delAct = menu.addAction(I18n::tr("Törlés", "Delete"));
            QAction* chosen = menu.exec(bmBtn->mapToGlobal(pos));
            if (chosen == newTabAct) {
                openNewTab(url, m_activeContainerId, m_activeAppId);
            } else if (chosen == delAct) {
                QList<BookmarkItem> list = BookmarkStore::loadBookmarks();
                for (int i = 0; i < list.size(); ++i) {
                    if (list.at(i).url == url) {
                        list.removeAt(i);
                        break;
                    }
                }
                BookmarkStore::saveBookmarks(list);
                rebuildBookmarksBar();
                refreshBookmarksMenu();
                refreshUrlCompleter();
            }
        });
        m_bookmarksBarLayout->addWidget(bmBtn);
    }

    m_bookmarksBarLayout->addStretch(1);

    // 3. Quick actions on the right side of the bookmarks bar
    auto* addBmBtn = new QToolButton(m_bookmarksBarWidget);
    addBmBtn->setObjectName(QStringLiteral("NavButton"));
    addBmBtn->setText(QStringLiteral("+ ★"));
    addBmBtn->setToolTip(I18n::tr("Aktuális oldal mentése a könyvjelzőkhöz (Ctrl+D)", "Bookmark current page (Ctrl+D)"));
    connect(addBmBtn, &QToolButton::clicked, this, &MainWindow::toggleBookmarkCurrentPage);
    m_bookmarksBarLayout->addWidget(addBmBtn);

    auto* addFolderBtn = new QToolButton(m_bookmarksBarWidget);
    addFolderBtn->setObjectName(QStringLiteral("NavButton"));
    addFolderBtn->setText(QStringLiteral("+ 📁"));
    addFolderBtn->setToolTip(I18n::tr("Új könyvjelző-mappa létrehozása", "Create new bookmark folder"));
    connect(addFolderBtn, &QToolButton::clicked, this, &MainWindow::onAddBookmarkFolderRequested);
    m_bookmarksBarLayout->addWidget(addFolderBtn);
}

void MainWindow::refreshBookmarksMenu()
{
    if (!m_bookmarksMenu) {
        return;
    }
    m_bookmarksMenu->clear();
    m_bookmarksMenu->addAction(
        I18n::tr("Oldal mentése / törlése", "Bookmark / Unbookmark Page"),
        QKeySequence(QStringLiteral("Ctrl+D")),
        this,
        &MainWindow::toggleBookmarkCurrentPage
    );
    m_bookmarksMenu->addAction(
        I18n::tr("Új könyvjelző-mappa...", "New Bookmark Folder..."),
        this,
        &MainWindow::onAddBookmarkFolderRequested
    );
    m_bookmarksMenu->addSeparator();

    const QStringList folders = BookmarkStore::loadFolders();
    const QList<BookmarkItem> items = BookmarkStore::loadBookmarks();
    if (items.isEmpty() && folders.isEmpty()) {
        QAction* emptyAct = m_bookmarksMenu->addAction(I18n::tr("(Nincs könyvjelző)", "(No bookmarks)"));
        emptyAct->setEnabled(false);
        return;
    }
    for (const QString& folder : folders) {
        QMenu* sub = m_bookmarksMenu->addMenu(QStringLiteral("📁 ") + folder);
        for (const BookmarkItem& bm : items) {
            if (bm.folder != folder) continue;
            const QString label = bm.title.size() > 36 ? bm.title.left(34) + QStringLiteral("…") : bm.title;
            sub->addAction(label, this, [this, url = bm.url]() {
                openNewTab(url, m_activeContainerId, m_activeAppId);
            });
        }
    }
    for (const BookmarkItem& bm : items) {
        if (!bm.folder.isEmpty()) continue;
        const QString label = bm.title.size() > 36 ? bm.title.left(34) + QStringLiteral("…") : bm.title;
        m_bookmarksMenu->addAction(label, this, [this, url = bm.url]() {
            openNewTab(url, m_activeContainerId, m_activeAppId);
        });
    }
}

void MainWindow::refreshUrlCompleter()
{
    if (!m_urlCompleter) {
        return;
    }
    m_urlCompleter->setModel(new QStringListModel(BookmarkStore::completionUrls(), m_urlCompleter));
}

void MainWindow::saveSession() const
{
    PortablePaths::ensureDirectories();
    QJsonArray arr;
    for (const TabEntry& entry : m_tabs) {
        if (!entry.view) {
            continue;
        }
        QJsonObject obj;
        obj.insert(QStringLiteral("url"), entry.view->url().toString());
        obj.insert(QStringLiteral("containerId"), entry.containerId);
        obj.insert(QStringLiteral("appId"), entry.appId);
        obj.insert(QStringLiteral("isPinned"), entry.isPinned);
        arr.append(obj);
    }

    QFile file(PortablePaths::sessionFilePath());
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        file.write(QJsonDocument(arr).toJson(QJsonDocument::Indented));
    }
}

bool MainWindow::restoreSession()
{
    if (m_settings.sessionRestoreMode == QLatin1String("never")) {
        return false;
    }

    QFile file(PortablePaths::sessionFilePath());
    if (!file.exists() || !file.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isArray() || doc.array().isEmpty()) {
        return false;
    }

    if (m_settings.sessionRestoreMode == QLatin1String("ask")) {
        const auto answer = QMessageBox::question(
            this,
            I18n::tr("Előző munkamenet", "Previous Session"),
            I18n::tr(
                "Találtam egy mentett előző munkamenetet (%1 fül). Folytatod?",
                "Found a saved previous session (%1 tabs). Restore it?"
            ).arg(doc.array().size()),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::Yes
        );
        if (answer != QMessageBox::Yes) {
            return false;
        }
    }

    int restored = 0;
    for (const QJsonValue& val : doc.array()) {
        const QJsonObject obj = val.toObject();
        const QUrl url(obj.value(QStringLiteral("url")).toString());
        const QString containerId = obj.value(QStringLiteral("containerId")).toString(QStringLiteral("default"));
        const QString appId = obj.value(QStringLiteral("appId")).toString(QStringLiteral("ws_default"));
        const bool pinned = obj.value(QStringLiteral("isPinned")).toBool(false);

        if (url.isValid()) {
            m_activeContainerId = containerId;
            m_activeAppId = appId;
            openNewTab(url, containerId, appId);
            if (pinned && !m_tabs.isEmpty()) {
                m_tabs.last().isPinned = true;
            }
            restored++;
        }
    }

    if (restored > 0) {
        m_sidebar->setActiveApp(m_activeAppId);
        rebuildTabBarForContainer(m_activeContainerId);
        return true;
    }
    return false;
}

void MainWindow::showTabContextMenu(int barIdx, const QPoint& globalPos)
{
    if (barIdx < 0 || barIdx >= m_visibleTabIndices.size()) {
        return;
    }
    const int globalIdx = m_visibleTabIndices.at(barIdx);
    TabEntry& entry = m_tabs[globalIdx];

    QMenu menu(this);
    QAction* pinAct = menu.addAction(entry.isPinned
        ? I18n::tr("📌 Fül feloldása", "📌 Unpin Tab")
        : I18n::tr("📌 Fül rögzítése", "📌 Pin Tab"));
    QAction* muteAct = menu.addAction(entry.isMuted
        ? I18n::tr("🔊 Némítás feloldása", "🔊 Unmute Tab")
        : I18n::tr("🔇 Fül némítása", "🔇 Mute Tab"));
    QAction* dupAct = menu.addAction(I18n::tr("📑 Fül duplikálása", "📑 Duplicate Tab"));
    QAction* sleepAct = menu.addAction(I18n::tr("💤 Fül altatása most", "💤 Sleep Tab Now"));
    sleepAct->setEnabled(entry.view != currentWebView() && !entry.isPinned && !entry.isSleeping);
    menu.addSeparator();
    QAction* closeAct = menu.addAction(I18n::tr("✕ Fül bezárása", "✕ Close Tab"));
    closeAct->setEnabled(!entry.isPinned && m_visibleTabIndices.size() > 1);
    QAction* closeOthersAct = menu.addAction(I18n::tr("Másik fülek bezárása", "Close Other Tabs"));
    closeOthersAct->setEnabled(m_visibleTabIndices.size() > 1);

    QAction* chosen = menu.exec(globalPos);
    if (chosen == pinAct) {
        entry.isPinned = !entry.isPinned;
        const QString label = formatTabLabel(entry);
        m_tabBar->setTabText(barIdx, label);
        if (auto* item = m_verticalTabsList->item(barIdx)) item->setText(label);
    } else if (chosen == muteAct) {
        entry.isMuted = !entry.isMuted;
        if (auto* page = entry.view->page()) {
            page->setAudioMuted(entry.isMuted);
        }
        const QString label = formatTabLabel(entry);
        m_tabBar->setTabText(barIdx, label);
        if (auto* item = m_verticalTabsList->item(barIdx)) item->setText(label);
    } else if (chosen == dupAct) {
        openNewTab(entry.view->url(), entry.containerId, entry.appId);
    } else if (chosen == sleepAct) {
        sleepTabAt(globalIdx);
    } else if (chosen == closeAct) {
        onTabCloseRequested(barIdx);
    } else if (chosen == closeOthersAct) {
        QWebEngineView* keepView = entry.view;
        const QString cid = entry.containerId;
        for (int i = m_tabs.size() - 1; i >= 0; --i) {
            if (m_tabs.at(i).containerId == cid && m_tabs.at(i).view != keepView && !m_tabs.at(i).isPinned) {
                if (m_tabs.at(i).savedMemoryMb > 0) {
                    m_savedMemoryMb = (m_savedMemoryMb >= m_tabs.at(i).savedMemoryMb)
                        ? (m_savedMemoryMb - m_tabs.at(i).savedMemoryMb) : 0;
                }
                QWebEngineView* v = m_tabs.at(i).view;
                m_tabs.removeAt(i);
                m_tabStack->removeWidget(v);
                v->deleteLater();
            }
        }
        rebuildTabBarForContainer(cid, keepView);
        syncSidebarState();
        if (auto* active = currentWebView(); active && active->url().toString() == QLatin1String("about:blank")) {
            applyBlankWallpaper(active);
        }
    }
}

void MainWindow::buildDownloadsMenu(QMenu* menu)
{
    menu->clear();
    if (m_downloads.isEmpty()) {
        QAction* emptyAct = menu->addAction(I18n::tr("(Nincs letöltés ebben a munkamenetben)", "(No downloads in this session)"));
        emptyAct->setEnabled(false);
    } else {
        const int maxShow = qMin(12, m_downloads.size());
        for (int i = 0; i < maxShow; ++i) {
            const DownloadEntry& d = m_downloads.at(i);
            QString statusText;
            if (d.failed) {
                statusText = I18n::tr("Sikertelen", "Failed");
            } else if (d.finished) {
                statusText = I18n::tr("Kész", "Done");
            } else if (d.totalBytes > 0) {
                const int pct = qBound(0, static_cast<int>((d.receivedBytes * 100) / d.totalBytes), 100);
                statusText = QStringLiteral("%1%").arg(pct);
            } else {
                statusText = I18n::tr("Folyamatban...", "In progress...");
            }
            const QString label = QStringLiteral("%1 — %2").arg(d.fileName, statusText);
            menu->addAction(label, this, [path = d.filePath]() {
                if (QFileInfo::exists(path)) {
                    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
                }
            });
        }
        menu->addSeparator();
        menu->addAction(I18n::tr("Lista ürítése", "Clear list"), this, [this]() {
            m_downloads.clear();
            m_downloadsButton->setText(QStringLiteral("⬇"));
        });
    }
    menu->addSeparator();
    menu->addAction(I18n::tr("📂 Letöltések mappa megnyitása (Ctrl+J)", "📂 Open Downloads Folder (Ctrl+J)"), this, []() {
        PortablePaths::ensureDirectories();
        QDesktopServices::openUrl(QUrl::fromLocalFile(PortablePaths::downloadsDir()));
    });
}

QWebEngineView* MainWindow::currentWebView() const
{
    return qobject_cast<QWebEngineView*>(m_tabStack->currentWidget());
}

QUrl MainWindow::normalizeUrl(const QString& rawInput) const
{
    const QString trimmed = rawInput.trimmed();
    if (trimmed.isEmpty()) {
        return QUrl(m_settings.homepage);
    }
    if (trimmed.startsWith(QStringLiteral("about:"), Qt::CaseInsensitive)
        || (!trimmed.contains(QLatin1Char(' ')) && (trimmed.contains(QLatin1Char('.')) || trimmed.startsWith(QStringLiteral("http"))))) {
        return QUrl::fromUserInput(trimmed);
    }
    const QString encoded = QString::fromUtf8(QUrl::toPercentEncoding(trimmed));
    QString searchUrl = m_settings.searchEngineTemplate;
    if (searchUrl.contains(QStringLiteral("%1"))) {
        searchUrl.replace(QStringLiteral("%1"), encoded);
    } else {
        searchUrl.append(encoded);
    }
    return QUrl(searchUrl);
}

QString MainWindow::extractUnreadBadge(const QString& title) const
{
    static const QRegularExpression re(QStringLiteral(R"(^\s*[\(\[](\d+)[\)\]])"));
    const QRegularExpressionMatch match = re.match(title);
    if (match.hasMatch()) {
        return match.captured(1);
    }
    return QString();
}
