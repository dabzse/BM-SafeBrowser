#pragma once

#include <QString>

/**
 * @brief Lightweight built-in Hungarian / English localization helper.
 *        Keeps the portable binary self-contained without external .qm files.
 */
class I18n {
public:
    static void setLanguage(const QString& langCode);
    static QString language();
    static bool isEnglish();

    static QString tr(const char* hu, const char* en);
    static QString tr(const QString& hu, const QString& en);
};
