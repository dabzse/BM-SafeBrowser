#include "I18n.h"

namespace {
QString g_lang = QStringLiteral("hu");
}

void I18n::setLanguage(const QString& langCode)
{
    g_lang = (langCode.trimmed().toLower() == QLatin1String("en"))
        ? QStringLiteral("en")
        : QStringLiteral("hu");
}

QString I18n::language()
{
    return g_lang;
}

bool I18n::isEnglish()
{
    return g_lang == QLatin1String("en");
}

QString I18n::tr(const char* hu, const char* en)
{
    return isEnglish() ? QString::fromUtf8(en) : QString::fromUtf8(hu);
}

QString I18n::tr(const QString& hu, const QString& en)
{
    return isEnglish() ? en : hu;
}
