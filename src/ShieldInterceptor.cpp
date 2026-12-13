#include "ShieldInterceptor.h"

#include <QDir>
#include <QFile>
#include <QTextStream>
#include <QWebEngineUrlRequestInfo>

ShieldInterceptor::ShieldInterceptor(QObject* parent)
    : QWebEngineUrlRequestInterceptor(parent)
{
    loadDefaultRules();
}

void ShieldInterceptor::interceptRequest(QWebEngineUrlRequestInfo& info)
{
    const QUrl url = info.requestUrl();
    const QString host = url.host().toLower();
    if (host.isEmpty()) {
        return;
    }

    // Optional HTTPS-Only main-frame upgrade
    if (m_httpsOnly.load(std::memory_order_relaxed)
        && info.resourceType() == QWebEngineUrlRequestInfo::ResourceTypeMainFrame
        && url.scheme() == QLatin1String("http")
        && host != QLatin1String("localhost")
        && host != QLatin1String("127.0.0.1")) {
        QUrl upgraded = url;
        upgraded.setScheme(QStringLiteral("https"));
        info.redirect(upgraded);
        return;
    }

    if (!m_enabled.load(std::memory_order_relaxed)) {
        return;
    }

    // Never block top-level user navigation here
    if (info.resourceType() == QWebEngineUrlRequestInfo::ResourceTypeMainFrame) {
        return;
    }

    const QString firstPartyHost = info.firstPartyUrl().host().toLower();
    const bool isThirdParty = !firstPartyHost.isEmpty() && !isSameSiteOrSubdomain(firstPartyHost, host);
    const unsigned reqMask = resourceTypeMask(info.resourceType());

    bool shouldBlock = false;
    {
        QReadLocker locker(&m_lock);

        // 1. Check per-site uMatrix overrides first
        if (!firstPartyHost.isEmpty() && m_siteMatrices.contains(firstPartyHost)) {
            const SiteMatrix& matrix = m_siteMatrices[firstPartyHost];
            if (matchesHostSet(matrix.allowedDomains, host)) {
                return;
            }
            if (matchesHostSet(matrix.blockedDomains, host)) {
                shouldBlock = true;
            } else if (matrix.blockThirdPartyScripts
                       && isThirdParty
                       && (reqMask & static_cast<unsigned>(RuleTypeMask::Script))) {
                shouldBlock = true;
            }
        }

        // 2. Check global @@ exception rules
        if (!shouldBlock && matchesRuleMap(m_allowRules, host, reqMask, isThirdParty)) {
            return;
        }

        // 3. Check global block rules
        if (!shouldBlock && matchesRuleMap(m_blockRules, host, reqMask, isThirdParty)) {
            shouldBlock = true;
        }
    }

    if (shouldBlock) {
        info.block(true);
        const quint64 total = m_blockedCount.fetch_add(1, std::memory_order_relaxed) + 1;
        emit requestBlocked(info.firstPartyUrl(), url, total);
        emit requestBlockedDetail(
            firstPartyHost,
            host,
            resourceTypeName(info.resourceType()),
            url.toString(),
            total
        );
    }
}

void ShieldInterceptor::setEnabled(bool enabled)
{
    m_enabled.store(enabled, std::memory_order_relaxed);
}

bool ShieldInterceptor::isEnabled() const
{
    return m_enabled.load(std::memory_order_relaxed);
}

void ShieldInterceptor::setHttpsOnly(bool enabled)
{
    m_httpsOnly.store(enabled, std::memory_order_relaxed);
}

bool ShieldInterceptor::isHttpsOnly() const
{
    return m_httpsOnly.load(std::memory_order_relaxed);
}

void ShieldInterceptor::setSiteBlockThirdPartyScripts(const QString& siteHost, bool block)
{
    const QString key = siteHost.trimmed().toLower();
    if (key.isEmpty()) {
        return;
    }
    QWriteLocker locker(&m_lock);
    m_siteMatrices[key].blockThirdPartyScripts = block;
}

bool ShieldInterceptor::siteBlockThirdPartyScripts(const QString& siteHost) const
{
    const QString key = siteHost.trimmed().toLower();
    QReadLocker locker(&m_lock);
    return m_siteMatrices.value(key).blockThirdPartyScripts;
}

void ShieldInterceptor::setSiteDomainOverride(const QString& siteHost, const QString& targetHost, bool allow)
{
    const QString sKey = siteHost.trimmed().toLower();
    const QString tKey = targetHost.trimmed().toLower();
    if (sKey.isEmpty() || tKey.isEmpty()) {
        return;
    }
    QWriteLocker locker(&m_lock);
    SiteMatrix& matrix = m_siteMatrices[sKey];
    if (allow) {
        matrix.blockedDomains.remove(tKey);
        matrix.allowedDomains.insert(tKey);
    } else {
        matrix.allowedDomains.remove(tKey);
        matrix.blockedDomains.insert(tKey);
    }
}

void ShieldInterceptor::clearSiteDomainOverride(const QString& siteHost, const QString& targetHost)
{
    const QString sKey = siteHost.trimmed().toLower();
    const QString tKey = targetHost.trimmed().toLower();
    QWriteLocker locker(&m_lock);
    if (m_siteMatrices.contains(sKey)) {
        m_siteMatrices[sKey].allowedDomains.remove(tKey);
        m_siteMatrices[sKey].blockedDomains.remove(tKey);
    }
}

quint64 ShieldInterceptor::blockedCount() const
{
    return m_blockedCount.load(std::memory_order_relaxed);
}

void ShieldInterceptor::resetBlockedCount()
{
    m_blockedCount.store(0, std::memory_order_relaxed);
}

int ShieldInterceptor::loadListsDirectory(const QString& dirPath)
{
    QDir dir(dirPath);
    if (!dir.exists()) {
        return 0;
    }
    int totalAdded = 0;
    const QStringList files = dir.entryList(
        {QStringLiteral("*.txt"), QStringLiteral("*.list"), QStringLiteral("*.hosts")},
        QDir::Files
    );
    for (const QString& name : files) {
        totalAdded += loadBlocklistFile(dir.filePath(name));
    }
    return totalAdded;
}

int ShieldInterceptor::loadBlocklistFile(const QString& filePath)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return 0;
    }

    QHash<QString, FilterRule> newBlocks;
    QHash<QString, FilterRule> newAllows;

    QTextStream in(&file);
    while (!in.atEnd()) {
        QString line = in.readLine().trimmed().toLower();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')) || line.startsWith(QLatin1Char('!')) || line.startsWith(QLatin1Char('['))) {
            continue;
        }
        // Skip cosmetic/element-hiding rules for network interceptor
        if (line.contains(QStringLiteral("##")) || line.contains(QStringLiteral("#@#"))) {
            continue;
        }

        bool isException = false;
        if (line.startsWith(QStringLiteral("@@"))) {
            isException = true;
            line = line.mid(2);
        }

        FilterRule rule;
        const int dollarIdx = line.indexOf(QLatin1Char('$'));
        if (dollarIdx != -1) {
            const QString opts = line.mid(dollarIdx + 1);
            line = line.left(dollarIdx);

            unsigned mask = 0;
            const QStringList optList = opts.split(QLatin1Char(','), Qt::SkipEmptyParts);
            for (const QString& opt : optList) {
                if (opt == QLatin1String("third-party") || opt == QLatin1String("3p")) {
                    rule.thirdPartyOnly = true;
                } else if (opt == QLatin1String("script")) {
                    mask |= static_cast<unsigned>(RuleTypeMask::Script);
                } else if (opt == QLatin1String("image")) {
                    mask |= static_cast<unsigned>(RuleTypeMask::Image);
                } else if (opt == QLatin1String("subdocument") || opt == QLatin1String("frame")) {
                    mask |= static_cast<unsigned>(RuleTypeMask::SubFrame);
                } else if (opt == QLatin1String("xmlhttprequest") || opt == QLatin1String("xhr")) {
                    mask |= static_cast<unsigned>(RuleTypeMask::Xhr);
                } else if (opt == QLatin1String("stylesheet") || opt == QLatin1String("css")) {
                    mask |= static_cast<unsigned>(RuleTypeMask::Stylesheet);
                }
            }
            if (mask != 0) {
                rule.typeMask = mask;
            }
        }

        QString domain;
        if (line.startsWith(QStringLiteral("||"))) {
            line = line.mid(2);
            const int caret = line.indexOf(QLatin1Char('^'));
            if (caret != -1) line = line.left(caret);
            const int slash = line.indexOf(QLatin1Char('/'));
            if (slash != -1) line = line.left(slash);
            if (line.contains(QLatin1Char('.')) && !line.contains(QLatin1Char('*'))) {
                domain = line;
            }
        } else if (line.startsWith(QStringLiteral("0.0.0.0 ")) || line.startsWith(QStringLiteral("127.0.0.1 "))) {
            const QStringList parts = line.split(QLatin1Char(' '), Qt::SkipEmptyParts);
            if (parts.size() >= 2 && parts.at(1).contains(QLatin1Char('.'))) {
                domain = parts.at(1);
            }
        } else if (!line.contains(QLatin1Char(' ')) && !line.contains(QLatin1Char('/')) && !line.contains(QLatin1Char('*')) && line.contains(QLatin1Char('.'))) {
            domain = line;
        }

        if (!domain.isEmpty()) {
            if (isException) {
                newAllows.insert(domain, rule);
            } else {
                newBlocks.insert(domain, rule);
            }
        }
    }

    if (newBlocks.isEmpty() && newAllows.isEmpty()) {
        return 0;
    }

    QWriteLocker locker(&m_lock);
    const int before = m_blockRules.size() + m_allowRules.size();
    for (auto it = newBlocks.constBegin(); it != newBlocks.constEnd(); ++it) {
        m_blockRules.insert(it.key(), it.value());
    }
    for (auto it = newAllows.constBegin(); it != newAllows.constEnd(); ++it) {
        m_allowRules.insert(it.key(), it.value());
    }
    return (m_blockRules.size() + m_allowRules.size()) - before;
}

void ShieldInterceptor::loadDefaultRules()
{
    static const char* kDefaultDomains[] = {
        "doubleclick.net", "googlesyndication.com", "googleadservices.com",
        "google-analytics.com", "googletagmanager.com", "googletagservices.com",
        "pagead2.googlesyndication.com", "adservice.google.com", "connect.facebook.net",
        "pixel.facebook.com", "analytics.twitter.com", "ads-twitter.com",
        "bat.bing.com", "scorecardresearch.com", "quantserve.com",
        "outbrain.com", "taboola.com", "criteo.com", "criteo.net",
        "pubmatic.com", "rubiconproject.com", "openx.net", "adnxs.com",
        "amazon-adsystem.com", "hotjar.com", "mixpanel.com", "segment.io",
        "segment.com", "amplitude.com", "sentry.io", "clarity.ms",
        "omtrdc.net", "demdex.net", "krxd.net", "moatads.com",
        "chartbeat.com", "newrelic.com", "nr-data.net",
    };

    QWriteLocker locker(&m_lock);
    for (const char* domain : kDefaultDomains) {
        m_blockRules.insert(QString::fromLatin1(domain), FilterRule{});
    }
}

bool ShieldInterceptor::matchesRuleMap(const QHash<QString, FilterRule>& map,
                                       const QString& host,
                                       unsigned reqMask,
                                       bool isThirdParty) const
{
    auto checkRule = [&](const QString& candidate) -> bool {
        auto it = map.constFind(candidate);
        if (it == map.constEnd()) {
            return false;
        }
        const FilterRule& rule = it.value();
        if (rule.thirdPartyOnly && !isThirdParty) {
            return false;
        }
        return (rule.typeMask & reqMask) != 0;
    };

    if (checkRule(host)) {
        return true;
    }

    int dotIndex = host.indexOf(QLatin1Char('.'));
    while (dotIndex != -1) {
        if (checkRule(host.mid(dotIndex + 1))) {
            return true;
        }
        dotIndex = host.indexOf(QLatin1Char('.'), dotIndex + 1);
    }
    return false;
}

bool ShieldInterceptor::matchesHostSet(const QSet<QString>& set, const QString& host)
{
    if (set.contains(host)) {
        return true;
    }
    int dotIndex = host.indexOf(QLatin1Char('.'));
    while (dotIndex != -1) {
        if (set.contains(host.mid(dotIndex + 1))) {
            return true;
        }
        dotIndex = host.indexOf(QLatin1Char('.'), dotIndex + 1);
    }
    return false;
}

unsigned ShieldInterceptor::resourceTypeMask(int resourceType)
{
    switch (resourceType) {
    case QWebEngineUrlRequestInfo::ResourceTypeScript:
        return static_cast<unsigned>(RuleTypeMask::Script);
    case QWebEngineUrlRequestInfo::ResourceTypeImage:
        return static_cast<unsigned>(RuleTypeMask::Image);
    case QWebEngineUrlRequestInfo::ResourceTypeSubFrame:
        return static_cast<unsigned>(RuleTypeMask::SubFrame);
    case QWebEngineUrlRequestInfo::ResourceTypeXhr:
        return static_cast<unsigned>(RuleTypeMask::Xhr);
    case QWebEngineUrlRequestInfo::ResourceTypeStylesheet:
        return static_cast<unsigned>(RuleTypeMask::Stylesheet);
    default:
        return static_cast<unsigned>(RuleTypeMask::Any);
    }
}

QString ShieldInterceptor::resourceTypeName(int resourceType)
{
    switch (resourceType) {
    case QWebEngineUrlRequestInfo::ResourceTypeScript: return QStringLiteral("script");
    case QWebEngineUrlRequestInfo::ResourceTypeImage: return QStringLiteral("image");
    case QWebEngineUrlRequestInfo::ResourceTypeSubFrame: return QStringLiteral("frame");
    case QWebEngineUrlRequestInfo::ResourceTypeXhr: return QStringLiteral("xhr");
    case QWebEngineUrlRequestInfo::ResourceTypeStylesheet: return QStringLiteral("css");
    case QWebEngineUrlRequestInfo::ResourceTypePing: return QStringLiteral("ping");
    default: return QStringLiteral("other");
    }
}

bool ShieldInterceptor::isSameSiteOrSubdomain(const QString& firstPartyHost, const QString& requestHost)
{
    return requestHost == firstPartyHost
        || requestHost.endsWith(QLatin1Char('.') + firstPartyHost)
        || firstPartyHost.endsWith(QLatin1Char('.') + requestHost);
}
