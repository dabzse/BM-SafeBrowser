#pragma once

#include <QString>

class QApplication;

/**
 * @brief Provides Dark and Light QSS themes for BM::SafeBrowser().
 */
class Theme {
public:
    static QString stylesheet(const QString& themeName);
    static void apply(QApplication* app, const QString& themeName);
    static bool isLight(const QString& themeName);
};
