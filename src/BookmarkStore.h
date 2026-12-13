#pragma once

#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>
#include <QUrl>

struct BookmarkItem {
    QString title;
    QUrl url;
    QString folder; // Empty = root of bookmarks bar
};

struct HistoryItem {
    QString title;
    QUrl url;
    QDateTime visitedUtc;
};

/**
 * @brief Portable persistence for bookmarks + folders (data/bookmarks.json)
 *        and browsing history (data/history.json).
 */
class BookmarkStore {
public:
    static QList<BookmarkItem> loadBookmarks();
    static bool saveBookmarks(const QList<BookmarkItem>& items);

    static QStringList loadFolders();
    static bool saveFolders(const QStringList& folders);

    static QList<HistoryItem> loadHistory();
    static void recordVisit(const QString& title, const QUrl& url);
    static QStringList completionUrls();
};
