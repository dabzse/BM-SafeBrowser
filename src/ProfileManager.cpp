#include "ProfileManager.h"

#include "PortablePaths.h"
#include "ShieldInterceptor.h"
#include "WebExtensionBridge.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QWebEngineDownloadRequest>
#include <QWebEngineProfile>
#include <QWebEngineScript>
#include <QWebEngineScriptCollection>

ProfileManager::ProfileManager(QObject* parent)
    : QObject(parent)
    , m_shield(new ShieldInterceptor(this))
{
    PortablePaths::ensureDirectories();
    const QString customBlocklist = PortablePaths::blocklistFilePath();
    if (QFileInfo::exists(customBlocklist)) {
        m_shield->loadBlocklistFile(customBlocklist);
    }
    m_shield->loadListsDirectory(PortablePaths::listsDir());
}

void ProfileManager::setActiveUserProfile(const QString& userProfileId)
{
    m_activeUserProfile = userProfileId.trimmed().isEmpty()
        ? QStringLiteral("default")
        : userProfileId.trimmed();
}

QWebEngineProfile* ProfileManager::profileForContainer(const QString& containerId)
{
    const QString containerKey = containerId.isEmpty() ? QStringLiteral("default") : containerId;
    const QString fullKey = (m_activeUserProfile == QLatin1String("default"))
        ? containerKey
        : QStringLiteral("%1__%2").arg(m_activeUserProfile, containerKey);

    if (auto* existing = m_profiles.value(fullKey, nullptr)) {
        return existing;
    }

    auto* profile = new QWebEngineProfile(fullKey, this);

    const QString storageDir = (m_activeUserProfile == QLatin1String("default"))
        ? QDir(PortablePaths::containersDir()).filePath(containerKey)
        : QDir(PortablePaths::containersDir()).filePath(QStringLiteral("%1/%2").arg(m_activeUserProfile, containerKey));
    const QString cacheDir = QDir(storageDir).filePath(QStringLiteral("cache"));

    QDir().mkpath(storageDir);
    QDir().mkpath(cacheDir);

    profile->setPersistentStoragePath(storageDir);
    profile->setCachePath(cacheDir);
    profile->setPersistentCookiesPolicy(QWebEngineProfile::ForcePersistentCookies);
    configureProfile(profile);

    m_profiles.insert(fullKey, profile);
    return profile;
}

QWebEngineProfile* ProfileManager::privateProfile()
{
    if (!m_privateProfile) {
        m_privateProfile = new QWebEngineProfile(this);
        configureProfile(m_privateProfile);
    }
    return m_privateProfile;
}

void ProfileManager::setForcedDarkMode(bool enabled)
{
    m_forcedDarkMode = enabled;
    reloadUserScripts();
}

void ProfileManager::reloadUserScripts()
{
    for (QWebEngineProfile* profile : m_profiles) {
        applyScriptsToProfile(profile);
    }
    if (m_privateProfile) {
        applyScriptsToProfile(m_privateProfile);
    }
}

void ProfileManager::configureProfile(QWebEngineProfile* profile)
{
    profile->setUrlRequestInterceptor(m_shield);
    profile->setDownloadPath(PortablePaths::downloadsDir());

    connect(profile, &QWebEngineProfile::downloadRequested, this, [this](QWebEngineDownloadRequest* req) {
        req->setDownloadDirectory(PortablePaths::downloadsDir());
        req->accept();
        emit downloadRequested(req);
    });

    applyScriptsToProfile(profile);
}

void ProfileManager::applyScriptsToProfile(QWebEngineProfile* profile)
{
    if (!profile) {
        return;
    }
    profile->scripts()->clear();

    // 1. Optional Forced Dark Mode script (Dark Reader-light)
    if (m_forcedDarkMode) {
        QWebEngineScript darkScript;
        darkScript.setName(QStringLiteral("bm_forced_dark_mode"));
        darkScript.setInjectionPoint(QWebEngineScript::DocumentReady);
        darkScript.setWorldId(QWebEngineScript::ApplicationWorld);
        darkScript.setRunsOnSubFrames(true);
        darkScript.setSourceCode(QStringLiteral(
            "(function(){"
            "  if (location.href === 'about:blank') return;"
            "  var style = document.getElementById('bm-dark-style');"
            "  if (!style) {"
            "    style = document.createElement('style');"
            "    style.id = 'bm-dark-style';"
            "    style.textContent = 'html { filter: invert(0.9) hue-rotate(180deg) !important; background: #14161a !important; } "
            "img, video, picture, canvas, svg { filter: invert(1) hue-rotate(180deg) !important; }';"
            "    (document.head || document.documentElement).appendChild(style);"
            "  }"
            "})();"
        ));
        profile->scripts()->insert(darkScript);
    }

    // 2. Portable UserScripts from extensions/*.js
    QDir extDir(PortablePaths::extensionsDir());
    if (extDir.exists()) {
        const QStringList jsFiles = extDir.entryList({QStringLiteral("*.js")}, QDir::Files);
        for (const QString& fileName : jsFiles) {
            QFile f(extDir.filePath(fileName));
            if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
                continue;
            }
            QWebEngineScript script;
            script.setName(QStringLiteral("ext_") + fileName);
            script.setInjectionPoint(QWebEngineScript::DocumentReady);
            script.setWorldId(QWebEngineScript::ApplicationWorld);
            script.setRunsOnSubFrames(false);
            script.setSourceCode(QString::fromUtf8(f.readAll()));
            profile->scripts()->insert(script);
        }
    }

    // 3. Unpacked WebExtensions & .crx / .xpi content_scripts
    const QList<QWebEngineScript> webExtScripts = WebExtensionBridge::buildContentScripts();
    for (const QWebEngineScript& s : webExtScripts) {
        profile->scripts()->insert(s);
    }
}
