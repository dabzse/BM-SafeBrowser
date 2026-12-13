#pragma once

#include <QHash>
#include <QReadWriteLock>
#include <QSet>
#include <QString>
#include <QUrl>
#include <QWebEngineUrlRequestInterceptor>
#include <atomic>

/**
 * @brief Brave + uBlock + uMatrix inspired network-layer filter & HTTPS-Only engine.
 *
 * Runs on Chromium's IO thread via QWebEngineUrlRequestInterceptor.
 * Supports:
 *  - Hosts files (`0.0.0.0 domain`, `127.0.0.1 domain`)
 *  - Adblock / EasyList / uBO domain rules (`||domain^`, `@@||exception^`, `$script`, `$third-party`, etc.)
 *  - uMatrix-style per-site allow/block overrides and 3rd-party script blocking
 *  - HTTPS-Only main-frame upgrade
 */
class ShieldInterceptor : public QWebEngineUrlRequestInterceptor {
    Q_OBJECT

public:
    explicit ShieldInterceptor(QObject* parent = nullptr);

    void interceptRequest(QWebEngineUrlRequestInfo& info) override;

    void setEnabled(bool enabled);
    bool isEnabled() const;

    void setHttpsOnly(bool enabled);
    bool isHttpsOnly() const;

    // uMatrix-style per-site controls
    void setSiteBlockThirdPartyScripts(const QString& siteHost, bool block);
    bool siteBlockThirdPartyScripts(const QString& siteHost) const;
    void setSiteDomainOverride(const QString& siteHost, const QString& targetHost, bool allow);
    void clearSiteDomainOverride(const QString& siteHost, const QString& targetHost);

    quint64 blockedCount() const;
    void resetBlockedCount();

    /**
     * @brief Loads additional domain/adblock rules from a single file.
     * @return Number of rules added.
     */
    int loadBlocklistFile(const QString& filePath);

    /**
     * @brief Loads all .txt / .list / .hosts files from a directory (e.g. data/lists/).
     * @return Total number of rules added.
     */
    int loadListsDirectory(const QString& dirPath);

signals:
    void requestBlocked(const QUrl& firstPartyUrl, const QUrl& blockedUrl, quint64 totalBlocked);
    void requestBlockedDetail(const QString& firstPartyHost,
                              const QString& blockedHost,
                              const QString& resourceType,
                              const QString& urlString,
                              quint64 totalBlocked);

private:
    enum class RuleTypeMask : unsigned {
        Any = 0xFF,
        Script = 1 << 0,
        Image = 1 << 1,
        SubFrame = 1 << 2,
        Xhr = 1 << 3,
        Stylesheet = 1 << 4,
    };

    struct FilterRule {
        unsigned typeMask = static_cast<unsigned>(RuleTypeMask::Any);
        bool thirdPartyOnly = false;
    };

    struct SiteMatrix {
        bool blockThirdPartyScripts = false;
        QSet<QString> allowedDomains;
        QSet<QString> blockedDomains;
    };

    void loadDefaultRules();
    bool matchesRuleMap(const QHash<QString, FilterRule>& map,
                        const QString& host,
                        unsigned reqMask,
                        bool isThirdParty) const;
    static bool matchesHostSet(const QSet<QString>& set, const QString& host);
    static unsigned resourceTypeMask(int resourceType);
    static QString resourceTypeName(int resourceType);
    static bool isSameSiteOrSubdomain(const QString& firstPartyHost, const QString& requestHost);

    mutable QReadWriteLock m_lock;
    QHash<QString, FilterRule> m_blockRules;
    QHash<QString, FilterRule> m_allowRules;
    QHash<QString, SiteMatrix> m_siteMatrices;
    std::atomic<bool> m_enabled{true};
    std::atomic<bool> m_httpsOnly{false};
    std::atomic<quint64> m_blockedCount{0};
};
