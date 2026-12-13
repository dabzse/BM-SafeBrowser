#pragma once

#include <QList>
#include <QString>
#include <QWebEngineScript>

struct LoadedExtensionInfo {
    QString name;
    QString version;
    QString sourcePath;
    int scriptCount = 0;
};

/**
 * @brief Portable WebExtension content-script bridge for unpacked extensions,
 *        Chrome (.crx), and Firefox (.xpi) packages.
 */
class WebExtensionBridge {
public:
    /**
     * @brief Unpacks any new .crx / .xpi / .zip packages into extensions/unpacked/
     *        and builds QWebEngineScripts from manifest.json content_scripts.
     */
    static QList<QWebEngineScript> buildContentScripts(QList<LoadedExtensionInfo>* outInfo = nullptr);

private:
    static void unpackArchivesInDir(const QString& sourceDir, const QString& unpackedRoot);
    static bool unpackCrxOrZip(const QString& archivePath, const QString& destDir);
    static void parseManifestDir(const QString& extDir,
                                 QList<QWebEngineScript>& outScripts,
                                 QList<LoadedExtensionInfo>* outInfo);
    static QString buildMatchGuardJs(const QStringList& matches);
};
