#include "BookmarkStore.h"

#include "PortablePaths.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>

namespace {
QString historyFilePath()
{
    return QDir(PortablePaths::dataDir()).filePath(QStringLiteral("history.json"));
}

void saveBookmarksPayload(const QList<BookmarkItem>& items, const QStringList& folders)
{
    PortablePaths::ensureDirectories();
    QJsonArray bmArr;
    for (const BookmarkItem& item : items) {
        QJsonObject obj;
        obj.insert(QStringLiteral("title"), item.title);
        obj.insert(QStringLiteral("url"), item.url.toString());
        if (!item.folder.isEmpty()) {
            obj.insert(QStringLiteral("folder"), item.folder);
        }
        bmArr.append(obj);
    }

    QJsonArray folderArr;
    for (const QString& f : folders) {
        if (!f.trimmed().isEmpty()) {
            folderArr.append(f.trimmed());
        }
    }

    QJsonObject root;
    root.insert(QStringLiteral("folders"), folderArr);
    root.insert(QStringLiteral("bookmarks"), bmArr);

    QFile file(PortablePaths::bookmarksFilePath());
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    }
}
} // namespace

QList<BookmarkItem> BookmarkStore::loadBookmarks()
{
    QList<BookmarkItem> items;
    QFile file(PortablePaths::bookmarksFilePath());
    if (!file.exists() || !file.open(QIODevice::ReadOnly)) {
        return items;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());

    QJsonArray arr;
    if (doc.isObject()) {
        arr = doc.object().value(QStringLiteral("bookmarks")).toArray();
    } else if (doc.isArray()) {
        arr = doc.array();
    }

    for (const QJsonValue& val : arr) {
        const QJsonObject obj = val.toObject();
        BookmarkItem item{
            obj.value(QStringLiteral("title")).toString(),
            QUrl(obj.value(QStringLiteral("url")).toString()),
            obj.value(QStringLiteral("folder")).toString()
        };
        if (item.url.isValid() && !item.url.isEmpty()) {
            items.append(item);
        }
    }
    return items;
}

bool BookmarkStore::saveBookmarks(const QList<BookmarkItem>& items)
{
    saveBookmarksPayload(items, loadFolders());
    return true;
}

QStringList BookmarkStore::loadFolders()
{
    QStringList folders;
    QFile file(PortablePaths::bookmarksFilePath());
    if (!file.exists() || !file.open(QIODevice::ReadOnly)) {
        return folders;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject()) {
        return folders;
    }
    const QJsonArray arr = doc.object().value(QStringLiteral("folders")).toArray();
    for (const QJsonValue& val : arr) {
        const QString name = val.toString().trimmed();
        if (!name.isEmpty() && !folders.contains(name)) {
            folders.append(name);
        }
    }
    return folders;
}

bool BookmarkStore::saveFolders(const QStringList& folders)
{
    saveBookmarksPayload(loadBookmarks(), folders);
    return true;
}

QList<HistoryItem> BookmarkStore::loadHistory()
{
    QList<HistoryItem> items;
    QFile file(historyFilePath());
    if (!file.exists() || !file.open(QIODevice::ReadOnly)) {
        return items;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isArray()) {
        return items;
    }
    for (const QJsonValue& val : doc.array()) {
        const QJsonObject obj = val.toObject();
        HistoryItem item{
            obj.value(QStringLiteral("title")).toString(),
            QUrl(obj.value(QStringLiteral("url")).toString()),
            QDateTime::fromString(obj.value(QStringLiteral("visitedUtc")).toString(), Qt::ISODate)
        };
        if (item.url.isValid() && !item.url.isEmpty()) {
            items.append(item);
        }
    }
    return items;
}

void BookmarkStore::recordVisit(const QString& title, const QUrl& url)
{
    const QString urlStr = url.toString();
    if (!url.isValid() || urlStr.isEmpty() || urlStr == QLatin1String("about:blank")) {
        return;
    }

    QList<HistoryItem> items = loadHistory();
    items.prepend({title.isEmpty() ? urlStr : title, url, QDateTime::currentDateTimeUtc()});
    if (items.size() > 300) {
        items = items.mid(0, 300);
    }

    PortablePaths::ensureDirectories();
    QJsonArray arr;
    for (const HistoryItem& item : items) {
        QJsonObject obj;
        obj.insert(QStringLiteral("title"), item.title);
        obj.insert(QStringLiteral("url"), item.url.toString());
        obj.insert(QStringLiteral("visitedUtc"), item.visitedUtc.toString(Qt::ISODate));
        arr.append(obj);
    }
    QFile file(historyFilePath());
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        file.write(QJsonDocument(arr).toJson(QJsonDocument::Indented));
    }
}

QStringList BookmarkStore::completionUrls()
{
    QSet<QString> seen;
    QStringList out;
    for (const BookmarkItem& b : loadBookmarks()) {
        const QString s = b.url.toString();
        if (!seen.contains(s)) {
            seen.insert(s);
            out.append(s);
        }
    }
    for (const HistoryItem& h : loadHistory()) {
        const QString s = h.url.toString();
        if (!seen.contains(s)) {
            seen.insert(s);
            out.append(s);
        }
    }
    return out;
}
