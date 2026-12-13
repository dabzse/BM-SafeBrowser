#include "SidePanelWidget.h"

#include "I18n.h"
#include "PortablePaths.h"

#include <QAction>
#include <QCheckBox>
#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTabWidget>
#include <QTextEdit>
#include <QUrlQuery>
#include <QVBoxLayout>

SidePanelWidget::SidePanelWidget(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("RightPanel"));
    setMinimumWidth(310);

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(6, 6, 6, 6);
    rootLayout->setSpacing(6);

    m_tabs = new QTabWidget(this);

    // Tab 1: Dissenter-style URL Comment / Annotation Layer
    auto* commentsTab = new QWidget(m_tabs);
    auto* commentsLayout = new QVBoxLayout(commentsTab);
    commentsLayout->setSpacing(8);

    m_urlLabel = new QLabel(I18n::tr("Nincs aktív URL", "No active URL"), commentsTab);
    m_urlLabel->setWordWrap(true);
    m_urlLabel->setStyleSheet(QStringLiteral("color: #8fa1b3; font-size: 13px;"));
    commentsLayout->addWidget(m_urlLabel);

    m_commentList = new QListWidget(commentsTab);
    m_commentList->setWordWrap(true);
    commentsLayout->addWidget(m_commentList, 1);

    m_authorEdit = new QLineEdit(commentsTab);
    m_authorEdit->setPlaceholderText(I18n::tr("Név / Handle (alapértelmezett: Én)", "Name / Handle (default: Me)"));
    commentsLayout->addWidget(m_authorEdit);

    m_commentInput = new QTextEdit(commentsTab);
    m_commentInput->setPlaceholderText(I18n::tr("Megjegyzés vagy komment ehhez az oldalhoz...", "Add a note or comment for this page..."));
    m_commentInput->setMaximumHeight(80);
    commentsLayout->addWidget(m_commentInput);

    m_postButton = new QPushButton(I18n::tr("Komment küldése", "Post Comment"), commentsTab);
    connect(m_postButton, &QPushButton::clicked, this, &SidePanelWidget::onPostComment);
    commentsLayout->addWidget(m_postButton);

    m_tabs->addTab(commentsTab, I18n::tr("💬 Kommentek", "💬 Comments"));

    // Tab 2: Brave Shields + uBlock / uMatrix Inspector
    auto* toolsTab = new QWidget(m_tabs);
    auto* toolsLayout = new QVBoxLayout(toolsTab);
    toolsLayout->setSpacing(8);

    m_shieldStatusLabel = new QLabel(I18n::tr("Védelem állapota: Aktív", "Shield status: Active"), toolsTab);
    m_blockedCountLabel = new QLabel(I18n::tr("Összes blokkolt kérés: 0", "Total blocked requests: 0"), toolsTab);

    m_httpsOnlyCheck = new QCheckBox(I18n::tr("HTTPS-Only mód (http → https)", "HTTPS-Only mode (http → https)"), toolsTab);
    connect(m_httpsOnlyCheck, &QCheckBox::toggled, this, &SidePanelWidget::httpsOnlyToggled);

    m_block3pScriptsCheck = new QCheckBox(I18n::tr("uMatrix: 3. feles szkriptek tiltása itt", "uMatrix: Block 3rd-party scripts here"), toolsTab);
    connect(m_block3pScriptsCheck, &QCheckBox::toggled, this, [this](bool checked) {
        if (!m_currentHost.isEmpty()) {
            emit siteThirdPartyScriptsToggled(m_currentHost, checked);
        }
    });

    auto* listHeader = new QLabel(I18n::tr("Blokkolt elemek ezen az oldalon (jobb klikk: szabály):", "Blocked items on this site (right-click: rule):"), toolsTab);
    listHeader->setWordWrap(true);
    listHeader->setStyleSheet(QStringLiteral("color: #8fa1b3; font-size: 13px;"));

    m_blockedList = new QListWidget(toolsTab);
    m_blockedList->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_blockedList, &QListWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        QListWidgetItem* item = m_blockedList->itemAt(pos);
        if (!item || m_currentHost.isEmpty()) {
            return;
        }
        const QString targetHost = item->data(Qt::UserRole).toString();
        if (targetHost.isEmpty()) {
            return;
        }
        QMenu menu(this);
        QAction* allowAct = menu.addAction(I18n::tr("✓ Engedélyezés itt: %1", "✓ Allow here: %1").arg(targetHost));
        QAction* blockAct = menu.addAction(I18n::tr("✕ Szigorú tiltás itt: %1", "✕ Block here: %1").arg(targetHost));
        QAction* chosen = menu.exec(m_blockedList->mapToGlobal(pos));
        if (chosen == allowAct) {
            emit siteDomainOverrideRequested(m_currentHost, targetHost, true);
        } else if (chosen == blockAct) {
            emit siteDomainOverrideRequested(m_currentHost, targetHost, false);
        }
    });

    auto* cleanUrlBtn = new QPushButton(I18n::tr("🧹 Tiszta link másolása", "🧹 Copy Clean Link"), toolsTab);
    connect(cleanUrlBtn, &QPushButton::clicked, this, &SidePanelWidget::onCopyCleanUrl);

    auto* openListsBtn = new QPushButton(I18n::tr("📂 Szűrőlisták mappa (data/lists)", "📂 Filter Lists Folder (data/lists)"), toolsTab);
    connect(openListsBtn, &QPushButton::clicked, this, []() {
        PortablePaths::ensureDirectories();
        QDesktopServices::openUrl(QUrl::fromLocalFile(PortablePaths::listsDir()));
    });

    auto* sleepNowBtn = new QPushButton(I18n::tr("💤 Inaktív fülek altatása most", "💤 Sleep Inactive Tabs Now"), toolsTab);
    connect(sleepNowBtn, &QPushButton::clicked, this, &SidePanelWidget::sleepInactiveTabsRequested);

    toolsLayout->addWidget(m_shieldStatusLabel);
    toolsLayout->addWidget(m_blockedCountLabel);
    toolsLayout->addWidget(m_httpsOnlyCheck);
    toolsLayout->addWidget(m_block3pScriptsCheck);
    toolsLayout->addWidget(listHeader);
    toolsLayout->addWidget(m_blockedList, 1);
    toolsLayout->addWidget(cleanUrlBtn);
    toolsLayout->addWidget(openListsBtn);
    toolsLayout->addWidget(sleepNowBtn);

    m_tabs->addTab(toolsTab, I18n::tr("🛡 Védelem & uMatrix", "🛡 Shields & uMatrix"));

    // Tab 3: Reading List
    auto* readingTab = new QWidget(m_tabs);
    auto* readingLayout = new QVBoxLayout(readingTab);
    readingLayout->setSpacing(8);

    auto* addReadingBtn = new QPushButton(I18n::tr("+ Aktuális oldal mentése későbbre", "+ Save Current Page for Later"), readingTab);
    connect(addReadingBtn, &QPushButton::clicked, this, &SidePanelWidget::onAddToReadingList);

    m_readingListWidget = new QListWidget(readingTab);
    m_readingListWidget->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_readingListWidget, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) {
        const QUrl url(item->data(Qt::UserRole).toString());
        if (url.isValid()) {
            emit openUrlRequested(url);
        }
    });
    connect(m_readingListWidget, &QListWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        const int row = m_readingListWidget->row(m_readingListWidget->itemAt(pos));
        if (row < 0 || row >= m_readingList.size()) {
            return;
        }
        QMenu menu(this);
        QAction* openAct = menu.addAction(QStringLiteral("Megnyitás új fülön"));
        QAction* delAct = menu.addAction(QStringLiteral("Törlés az olvasási listából"));
        QAction* chosen = menu.exec(m_readingListWidget->mapToGlobal(pos));
        if (chosen == openAct) {
            emit openUrlRequested(m_readingList.at(row).url);
        } else if (chosen == delAct) {
            m_readingList.removeAt(row);
            saveReadingListToDisk();
            refreshReadingList();
        }
    });

    readingLayout->addWidget(addReadingBtn);
    readingLayout->addWidget(m_readingListWidget, 1);
    m_tabs->addTab(readingTab, I18n::tr("📖 Olvasási lista", "📖 Reading List"));

    rootLayout->addWidget(m_tabs);

    loadCommentsFromDisk();
    loadReadingListFromDisk();
    refreshReadingList();
}

void SidePanelWidget::setCurrentPageTitle(const QString& title)
{
    m_currentTitle = title;
}

void SidePanelWidget::addCurrentToReadingList()
{
    onAddToReadingList();
}

void SidePanelWidget::showReadingListTab()
{
    if (m_tabs && m_tabs->count() >= 3) {
        m_tabs->setCurrentIndex(2);
    }
}

void SidePanelWidget::setCurrentUrl(const QUrl& url)
{
    m_currentUrl = url;
    m_currentKey = normalizeUrlKey(url);
    m_currentHost = url.host().toLower();
    m_urlLabel->setText(m_currentKey.isEmpty()
        ? QStringLiteral("Nincs aktív URL")
        : QStringLiteral("Oldal: %1").arg(m_currentKey));
    m_block3pScriptsCheck->setEnabled(!m_currentHost.isEmpty());
    refreshCommentList();
    refreshBlockedList();
}

void SidePanelWidget::setShieldStatus(bool enabled, quint64 totalBlocked)
{
    m_shieldStatusLabel->setText(enabled
        ? QStringLiteral("Védelem állapota: Aktív")
        : QStringLiteral("Védelem állapota: Kikapcsolva"));
    m_blockedCountLabel->setText(QStringLiteral("Összes blokkolt kérés: %1").arg(totalBlocked));
}

void SidePanelWidget::setHttpsOnlyChecked(bool enabled)
{
    QSignalBlocker blocker(m_httpsOnlyCheck);
    m_httpsOnlyCheck->setChecked(enabled);
}

void SidePanelWidget::setSiteThirdPartyScriptsBlocked(bool blocked)
{
    QSignalBlocker blocker(m_block3pScriptsCheck);
    m_block3pScriptsCheck->setChecked(blocked);
}

void SidePanelWidget::recordBlockedRequest(const QString& firstPartyHost,
                                           const QString& blockedHost,
                                           const QString& resourceType)
{
    const QString siteKey = firstPartyHost.isEmpty() ? m_currentHost : firstPartyHost.toLower();
    if (siteKey.isEmpty() || blockedHost.isEmpty()) {
        return;
    }
    const QString entryKey = QStringLiteral("%1|%2").arg(resourceType, blockedHost);
    m_blockedBySite[siteKey][entryKey] += 1;

    if (siteKey == m_currentHost) {
        refreshBlockedList();
    }
}

void SidePanelWidget::onPostComment()
{
    if (m_currentKey.isEmpty()) {
        return;
    }

    const QString text = m_commentInput->toPlainText().trimmed();
    if (text.isEmpty()) {
        return;
    }

    const QString author = m_authorEdit->text().trimmed().isEmpty()
        ? QStringLiteral("Én")
        : m_authorEdit->text().trimmed();

    CommentEntry entry{author, text, QDateTime::currentDateTimeUtc()};
    m_commentsByUrl[m_currentKey].append(entry);
    m_commentInput->clear();

    saveCommentsToDisk();
    refreshCommentList();
}

void SidePanelWidget::onCopyCleanUrl()
{
    if (m_currentKey.isEmpty()) {
        return;
    }
    if (auto* clipboard = QGuiApplication::clipboard()) {
        clipboard->setText(m_currentKey);
    }
}

void SidePanelWidget::refreshCommentList()
{
    m_commentList->clear();
    const QList<CommentEntry> entries = m_commentsByUrl.value(m_currentKey);
    if (entries.isEmpty()) {
        m_commentList->addItem(QStringLiteral("Még nincs komment ehhez az URL-hez."));
        return;
    }

    for (const CommentEntry& entry : entries) {
        const QString localTime = entry.createdUtc.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm"));
        m_commentList->addItem(QStringLiteral("[%1] %2:\n%3").arg(localTime, entry.author, entry.text));
    }
}

void SidePanelWidget::refreshBlockedList()
{
    m_blockedList->clear();
    const QHash<QString, int> siteBlocked = m_blockedBySite.value(m_currentHost);
    if (siteBlocked.isEmpty()) {
        m_blockedList->addItem(QStringLiteral("Nincs blokkolt elem ezen az oldalon."));
        return;
    }

    for (auto it = siteBlocked.constBegin(); it != siteBlocked.constEnd(); ++it) {
        const QStringList parts = it.key().split(QLatin1Char('|'));
        const QString type = parts.value(0);
        const QString host = parts.value(1);
        auto* item = new QListWidgetItem(QStringLiteral("[%1] %2 (×%3)").arg(type, host).arg(it.value()));
        item->setData(Qt::UserRole, host);
        m_blockedList->addItem(item);
    }
}

QString SidePanelWidget::normalizeUrlKey(const QUrl& url)
{
    if (!url.isValid() || url.host().isEmpty()) {
        return QString();
    }

    QUrl clean = url;
    clean.setFragment(QString());

    QUrlQuery query(clean);
    const QStringList trackingParams = {
        QStringLiteral("utm_source"), QStringLiteral("utm_medium"),
        QStringLiteral("utm_campaign"), QStringLiteral("utm_term"),
        QStringLiteral("utm_content"), QStringLiteral("fbclid"),
        QStringLiteral("gclid"), QStringLiteral("mc_cid"),
        QStringLiteral("mc_eid")
    };
    for (const QString& param : trackingParams) {
        query.removeAllQueryItems(param);
    }
    clean.setQuery(query);
    return clean.toString();
}

QString SidePanelWidget::commentsFilePath()
{
    PortablePaths::ensureDirectories();
    return PortablePaths::commentsFilePath();
}

void SidePanelWidget::loadCommentsFromDisk()
{
    QFile file(commentsFilePath());
    if (!file.exists() || !file.open(QIODevice::ReadOnly)) {
        return;
    }

    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject()) {
        return;
    }

    const QJsonObject root = doc.object();
    for (auto it = root.begin(); it != root.end(); ++it) {
        if (!it.value().isArray()) {
            continue;
        }
        QList<CommentEntry> list;
        const QJsonArray arr = it.value().toArray();
        for (const QJsonValue& val : arr) {
            const QJsonObject obj = val.toObject();
            CommentEntry entry;
            entry.author = obj.value(QStringLiteral("author")).toString(QStringLiteral("Én"));
            entry.text = obj.value(QStringLiteral("text")).toString();
            entry.createdUtc = QDateTime::fromString(obj.value(QStringLiteral("createdUtc")).toString(), Qt::ISODate);
            if (!entry.text.isEmpty()) {
                list.append(entry);
            }
        }
        if (!list.isEmpty()) {
            m_commentsByUrl.insert(it.key(), list);
        }
    }
}

void SidePanelWidget::saveCommentsToDisk() const
{
    QJsonObject root;
    for (auto it = m_commentsByUrl.constBegin(); it != m_commentsByUrl.constEnd(); ++it) {
        QJsonArray arr;
        for (const CommentEntry& entry : it.value()) {
            QJsonObject obj;
            obj.insert(QStringLiteral("author"), entry.author);
            obj.insert(QStringLiteral("text"), entry.text);
            obj.insert(QStringLiteral("createdUtc"), entry.createdUtc.toString(Qt::ISODate));
            arr.append(obj);
        }
        root.insert(it.key(), arr);
    }

    QFile file(commentsFilePath());
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    }
}

void SidePanelWidget::onAddToReadingList()
{
    if (!m_currentUrl.isValid() || m_currentUrl.toString() == QLatin1String("about:blank")) {
        return;
    }
    for (const ReadingListEntry& e : m_readingList) {
        if (e.url == m_currentUrl) {
            return;
        }
    }
    const QString title = m_currentTitle.isEmpty() ? m_currentUrl.host() : m_currentTitle;
    m_readingList.prepend({title, m_currentUrl, QDateTime::currentDateTimeUtc()});
    saveReadingListToDisk();
    refreshReadingList();
}

void SidePanelWidget::refreshReadingList()
{
    if (!m_readingListWidget) {
        return;
    }
    m_readingListWidget->clear();
    if (m_readingList.isEmpty()) {
        m_readingListWidget->addItem(QStringLiteral("Az olvasási lista üres."));
        return;
    }
    for (const ReadingListEntry& e : m_readingList) {
        auto* item = new QListWidgetItem(QStringLiteral("%1\n%2").arg(e.title, e.url.toString()));
        item->setData(Qt::UserRole, e.url.toString());
        m_readingListWidget->addItem(item);
    }
}

void SidePanelWidget::loadReadingListFromDisk()
{
    m_readingList.clear();
    QFile file(PortablePaths::readingListFilePath());
    if (!file.exists() || !file.open(QIODevice::ReadOnly)) {
        return;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isArray()) {
        return;
    }
    for (const QJsonValue& val : doc.array()) {
        const QJsonObject obj = val.toObject();
        ReadingListEntry e{
            obj.value(QStringLiteral("title")).toString(),
            QUrl(obj.value(QStringLiteral("url")).toString()),
            QDateTime::fromString(obj.value(QStringLiteral("addedUtc")).toString(), Qt::ISODate)
        };
        if (e.url.isValid()) {
            m_readingList.append(e);
        }
    }
}

void SidePanelWidget::saveReadingListToDisk() const
{
    PortablePaths::ensureDirectories();
    QJsonArray arr;
    for (const ReadingListEntry& e : m_readingList) {
        QJsonObject obj;
        obj.insert(QStringLiteral("title"), e.title);
        obj.insert(QStringLiteral("url"), e.url.toString());
        obj.insert(QStringLiteral("addedUtc"), e.addedUtc.toString(Qt::ISODate));
        arr.append(obj);
    }
    QFile file(PortablePaths::readingListFilePath());
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        file.write(QJsonDocument(arr).toJson(QJsonDocument::Indented));
    }
}
