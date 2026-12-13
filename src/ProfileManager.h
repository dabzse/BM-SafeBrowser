#pragma once

#include <QHash>
#include <QObject>
#include <QString>

class QWebEngineDownloadRequest;
class QWebEngineProfile;
class ShieldInterceptor;

/**
 * @brief Manages isolated QWebEngineProfile instances (Wavebox-style containers)
 *        with a shared Brave-style ShieldInterceptor, portable downloads,
 *        UserScripts (.js), and optional forced dark mode.
 */
class ProfileManager : public QObject {
    Q_OBJECT

public:
    explicit ProfileManager(QObject* parent = nullptr);
    ~ProfileManager() override = default;

    QWebEngineProfile* profileForContainer(const QString& containerId);
    QWebEngineProfile* privateProfile();
    ShieldInterceptor* shield() const { return m_shield; }

    void setActiveUserProfile(const QString& userProfileId);
    QString activeUserProfile() const { return m_activeUserProfile; }

    void setForcedDarkMode(bool enabled);
    bool isForcedDarkMode() const { return m_forcedDarkMode; }
    void reloadUserScripts();

signals:
    void downloadRequested(QWebEngineDownloadRequest* request);

private:
    void configureProfile(QWebEngineProfile* profile);
    void applyScriptsToProfile(QWebEngineProfile* profile);

    QHash<QString, QWebEngineProfile*> m_profiles;
    QWebEngineProfile* m_privateProfile = nullptr;
    ShieldInterceptor* m_shield = nullptr;
    QString m_activeUserProfile = QStringLiteral("default");
    bool m_forcedDarkMode = false;
};
