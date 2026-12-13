#include "AppSettings.h"
#include "MainWindow.h"
#include "PortablePaths.h"
#include "Theme.h"

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QFontDatabase>
#include <QIcon>
#include <QStringList>
#include <filesystem>
#include <fstream>
#include <string>

namespace {

void loadBundledFonts()
{
    const QStringList searchDirs = {
        PortablePaths::fontsDir(),
        QCoreApplication::applicationDirPath() + QStringLiteral("/resources/fonts"),
        QStringLiteral("fonts"),
        QStringLiteral("resources/fonts"),
    };

    const QStringList filters = {QStringLiteral("*.ttf"), QStringLiteral("*.otf")};
    for (const QString& dirPath : searchDirs) {
        QDir dir(dirPath);
        if (!dir.exists()) {
            continue;
        }
        const QStringList files = dir.entryList(filters, QDir::Files);
        for (const QString& file : files) {
            QFontDatabase::addApplicationFont(dir.filePath(file));
        }
    }
}

QIcon loadAppIcon()
{
    const QStringList candidates = {
        QDir(PortablePaths::iconsDir()).filePath(QStringLiteral("app_icon.svg")),
        QDir(PortablePaths::iconsDir()).filePath(QStringLiteral("app_icon.png")),
        QCoreApplication::applicationDirPath() + QStringLiteral("/resources/icons/app_icon.svg"),
        QStringLiteral("resources/icons/app_icon.svg"),
    };
    for (const QString& path : candidates) {
        if (QFileInfo::exists(path)) {
            return QIcon(path);
        }
    }
    return QIcon();
}

bool isConfiguredLightThemeBeforeQt()
{
    std::error_code ec;
    const auto exePath = std::filesystem::read_symlink("/proc/self/exe", ec);
    if (ec) {
        return false;
    }
    const auto settingsPath = exePath.parent_path() / "data" / "settings.json";
    std::ifstream in(settingsPath);
    if (!in.is_open()) {
        return false;
    }
    std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return content.find("\"theme\": \"light\"") != std::string::npos
        || content.find("\"theme\":\"light\"") != std::string::npos;
}

} // namespace

int main(int argc, char* argv[])
{
    if (!isConfiguredLightThemeBeforeQt()) {
        QByteArray flags = qgetenv("QTWEBENGINE_CHROMIUM_FLAGS");
        if (!flags.contains("preferredColorScheme")) {
            if (!flags.isEmpty()) {
                flags.append(' ');
            }
            flags.append("--blink-settings=preferredColorScheme=0");
            qputenv("QTWEBENGINE_CHROMIUM_FLAGS", flags);
        }
    }

    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("BM_SafeBrowser"));
    app.setApplicationVersion(QStringLiteral(BM_APP_VERSION));
    app.setOrganizationName(QStringLiteral("BM"));
    PortablePaths::ensureDirectories();
    loadBundledFonts();

    const QIcon appIcon = loadAppIcon();
    if (!appIcon.isNull()) {
        app.setWindowIcon(appIcon);
    }

    const AppSettings settings = AppSettings::load();
    Theme::apply(&app, settings.theme);

    MainWindow window;
    window.show();

    return app.exec();
}
