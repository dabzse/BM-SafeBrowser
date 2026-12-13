#include "WebExtensionBridge.h"

#include "PortablePaths.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>

QList<QWebEngineScript> WebExtensionBridge::buildContentScripts(QList<LoadedExtensionInfo>* outInfo)
{
    QList<QWebEngineScript> scripts;
    const QString unpackedRoot = QDir(PortablePaths::extensionsDir()).filePath(QStringLiteral("unpacked"));
    QDir().mkpath(unpackedRoot);

    unpackArchivesInDir(PortablePaths::extensionsDir(), unpackedRoot);
    unpackArchivesInDir(PortablePaths::pluginsDir(), unpackedRoot);

    auto scanParentDir = [&](const QString& parentDir) {
        QDir dir(parentDir);
        if (!dir.exists()) {
            return;
        }
        const QStringList subdirs = dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QString& sub : subdirs) {
            if (sub == QLatin1String("unpacked")) {
                continue;
            }
            const QString candidate = dir.filePath(sub);
            if (QFileInfo::exists(QDir(candidate).filePath(QStringLiteral("manifest.json")))) {
                parseManifestDir(candidate, scripts, outInfo);
            }
        }
    };

    scanParentDir(PortablePaths::extensionsDir());
    scanParentDir(PortablePaths::pluginsDir());
    scanParentDir(unpackedRoot);

    return scripts;
}

void WebExtensionBridge::unpackArchivesInDir(const QString& sourceDir, const QString& unpackedRoot)
{
    QDir dir(sourceDir);
    if (!dir.exists()) {
        return;
    }

    const QStringList archives = dir.entryList(
        {QStringLiteral("*.crx"), QStringLiteral("*.xpi"), QStringLiteral("*.zip")},
        QDir::Files
    );
    for (const QString& archiveName : archives) {
        const QString archivePath = dir.filePath(archiveName);
        const QString baseName = QFileInfo(archiveName).completeBaseName();
        const QString destDir = QDir(unpackedRoot).filePath(baseName);
        if (QFileInfo::exists(QDir(destDir).filePath(QStringLiteral("manifest.json")))) {
            continue;
        }
        unpackCrxOrZip(archivePath, destDir);
    }
}

bool WebExtensionBridge::unpackCrxOrZip(const QString& archivePath, const QString& destDir)
{
    QDir().mkpath(destDir);
    QString zipPath = archivePath;
    QString tempZip;

    if (archivePath.endsWith(QStringLiteral(".crx"), Qt::CaseInsensitive)) {
        QFile crxFile(archivePath);
        if (!crxFile.open(QIODevice::ReadOnly)) {
            return false;
        }
        const QByteArray data = crxFile.readAll();
        // CRX2/CRX3 prepends a binary header before the standard ZIP signature "PK\x03\x04".
        const int zipOffset = data.indexOf(QByteArrayView("PK\x03\x04"));
        if (zipOffset < 0) {
            return false;
        }
        tempZip = QDir(destDir).filePath(QStringLiteral("_crx_payload.zip"));
        QFile outZip(tempZip);
        if (!outZip.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            return false;
        }
        outZip.write(data.constData() + zipOffset, data.size() - zipOffset);
        outZip.close();
        zipPath = tempZip;
    }

    QProcess proc;
    proc.start(QStringLiteral("unzip"), {QStringLiteral("-o"), QStringLiteral("-q"), zipPath, QStringLiteral("-d"), destDir});
    const bool ok = proc.waitForFinished(15000) && proc.exitCode() == 0;

    if (!tempZip.isEmpty()) {
        QFile::remove(tempZip);
    }
    return ok;
}

void WebExtensionBridge::parseManifestDir(const QString& extDir,
                                            QList<QWebEngineScript>& outScripts,
                                            QList<LoadedExtensionInfo>* outInfo)
{
    QFile manifestFile(QDir(extDir).filePath(QStringLiteral("manifest.json")));
    if (!manifestFile.open(QIODevice::ReadOnly)) {
        return;
    }

    const QJsonDocument doc = QJsonDocument::fromJson(manifestFile.readAll());
    if (!doc.isObject()) {
        return;
    }

    const QJsonObject manifest = doc.object();
    LoadedExtensionInfo info;
    info.name = manifest.value(QStringLiteral("name")).toString(QFileInfo(extDir).fileName());
    info.version = manifest.value(QStringLiteral("version")).toString(QStringLiteral("1.0"));
    info.sourcePath = extDir;

    const QJsonArray contentScripts = manifest.value(QStringLiteral("content_scripts")).toArray();
    int idx = 0;
    for (const QJsonValue& csVal : contentScripts) {
        const QJsonObject cs = csVal.toObject();
        QStringList matches;
        for (const QJsonValue& m : cs.value(QStringLiteral("matches")).toArray()) {
            matches.append(m.toString());
        }

        const QString runAt = cs.value(QStringLiteral("run_at")).toString(QStringLiteral("document_idle"));
        QWebEngineScript::InjectionPoint point = QWebEngineScript::DocumentReady;
        if (runAt == QLatin1String("document_start")) {
            point = QWebEngineScript::DocumentCreation;
        } else if (runAt == QLatin1String("document_idle")) {
            point = QWebEngineScript::Deferred;
        }

        const QString guardJs = buildMatchGuardJs(matches);

        // Inject CSS files
        for (const QJsonValue& cssVal : cs.value(QStringLiteral("css")).toArray()) {
            QFile cssFile(QDir(extDir).filePath(cssVal.toString()));
            if (!cssFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
                continue;
            }
            const QString cssB64 = QString::fromLatin1(cssFile.readAll().toBase64());
            QWebEngineScript script;
            script.setName(QStringLiteral("webext_css_%1_%2").arg(info.name).arg(idx++));
            script.setInjectionPoint(QWebEngineScript::DocumentReady);
            script.setWorldId(QWebEngineScript::ApplicationWorld);
            script.setRunsOnSubFrames(cs.value(QStringLiteral("all_frames")).toBool(false));
            script.setSourceCode(QStringLiteral(
                "(function(){"
                "%1"
                "var s = document.createElement('style');"
                "s.textContent = atob('%2');"
                "(document.head || document.documentElement).appendChild(s);"
                "})();"
            ).arg(guardJs, cssB64));
            outScripts.append(script);
            info.scriptCount++;
        }

        // Inject JS files
        for (const QJsonValue& jsVal : cs.value(QStringLiteral("js")).toArray()) {
            QFile jsFile(QDir(extDir).filePath(jsVal.toString()));
            if (!jsFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
                continue;
            }
            QWebEngineScript script;
            script.setName(QStringLiteral("webext_js_%1_%2").arg(info.name).arg(idx++));
            script.setInjectionPoint(point);
            script.setWorldId(QWebEngineScript::ApplicationWorld);
            script.setRunsOnSubFrames(cs.value(QStringLiteral("all_frames")).toBool(false));
            script.setSourceCode(QStringLiteral("(function(){\n%1\n%2\n})();")
                .arg(guardJs, QString::fromUtf8(jsFile.readAll())));
            outScripts.append(script);
            info.scriptCount++;
        }
    }

    if (outInfo) {
        outInfo->append(info);
    }
}

QString WebExtensionBridge::buildMatchGuardJs(const QStringList& matches)
{
    if (matches.isEmpty() || matches.contains(QStringLiteral("<all_urls>")) || matches.contains(QStringLiteral("*://*/*"))) {
        return QString();
    }

    QStringList regexParts;
    for (const QString& pattern : matches) {
        QString escaped = pattern;
        escaped.replace(QStringLiteral("\\"), QStringLiteral("\\\\"));
        escaped.replace(QStringLiteral("."), QStringLiteral("\\."));
        escaped.replace(QStringLiteral("/"), QStringLiteral("\\/"));
        escaped.replace(QStringLiteral("*"), QStringLiteral(".*"));
        regexParts.append(QStringLiteral("/^%1$/i.test(location.href)").arg(escaped));
    }
    return QStringLiteral("if (!(%1)) return;\n").arg(regexParts.join(QStringLiteral(" || ")));
}
