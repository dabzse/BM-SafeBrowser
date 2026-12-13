#pragma once

#include <QDateTime>
#include <QHash>
#include <QList>
#include <QString>
#include <QUrl>
#include <QWidget>

class QCheckBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QTabWidget;
class QTextEdit;

struct CommentEntry {
    QString author;
    QString text;
    QDateTime createdUtc;
};

struct ReadingListEntry {
    QString title;
    QUrl url;
    QDateTime addedUtc;
};

/**
 * @brief Collapsible right side panel combining:
 *        1) Dissenter-style URL-level comment/annotation layer (local JSON store)
 *        2) Brave Shields + uBlock / uMatrix live blocked-request inspector & toggles
 */
class SidePanelWidget : public QWidget {
    Q_OBJECT

public:
    explicit SidePanelWidget(QWidget* parent = nullptr);

public slots:
    void setCurrentUrl(const QUrl& url);
    void setCurrentPageTitle(const QString& title);
    void addCurrentToReadingList();
    void showReadingListTab();
    void setShieldStatus(bool enabled, quint64 totalBlocked);
    void setHttpsOnlyChecked(bool enabled);
    void setSiteThirdPartyScriptsBlocked(bool blocked);
    void recordBlockedRequest(const QString& firstPartyHost,
                              const QString& blockedHost,
                              const QString& resourceType);

signals:
    void sleepInactiveTabsRequested();
    void httpsOnlyToggled(bool enabled);
    void siteThirdPartyScriptsToggled(const QString& siteHost, bool block);
    void siteDomainOverrideRequested(const QString& siteHost, const QString& targetHost, bool allow);
    void openUrlRequested(const QUrl& url);

private slots:
    void onPostComment();
    void onCopyCleanUrl();
    void onAddToReadingList();

private:
    void loadCommentsFromDisk();
    void saveCommentsToDisk() const;
    void loadReadingListFromDisk();
    void saveReadingListToDisk() const;
    void refreshCommentList();
    void refreshBlockedList();
    void refreshReadingList();
    static QString normalizeUrlKey(const QUrl& url);
    static QString commentsFilePath();

    QTabWidget* m_tabs = nullptr;

    // Dissenter-style comment layer widgets
    QLabel* m_urlLabel = nullptr;
    QListWidget* m_commentList = nullptr;
    QLineEdit* m_authorEdit = nullptr;
    QTextEdit* m_commentInput = nullptr;
    QPushButton* m_postButton = nullptr;

    // Brave + uBlock/uMatrix inspector widgets
    QLabel* m_shieldStatusLabel = nullptr;
    QLabel* m_blockedCountLabel = nullptr;
    QCheckBox* m_httpsOnlyCheck = nullptr;
    QCheckBox* m_block3pScriptsCheck = nullptr;
    QListWidget* m_blockedList = nullptr;

    // Reading list widgets
    QListWidget* m_readingListWidget = nullptr;

    QUrl m_currentUrl;
    QString m_currentTitle;
    QString m_currentKey;
    QString m_currentHost;
    QHash<QString, QList<CommentEntry>> m_commentsByUrl;
    QList<ReadingListEntry> m_readingList;
    QHash<QString, QHash<QString, int>> m_blockedBySite; // siteHost -> ("type|blockedHost" -> count)
};
