#include "Theme.h"

#include <QApplication>
#include <QGuiApplication>
#include <QPalette>
#include <QStyleHints>

namespace {

const char* kDarkStylesheet = R"(
    QMainWindow, QWidget {
        background-color: #14161a;
        color: #e6e8ec;
        font-family: "Inter", "Noto Sans", "Ubuntu", "Cantarell", "DejaVu Sans", "Liberation Sans", "Segoe UI", sans-serif;
        font-size: 14px;
    }

    QWidget#AppSidebar {
        background-color: #0e1013;
        border-right: 1px solid #232730;
    }

    QToolButton#SidebarAppButton, QToolButton#SidebarActionButton {
        background-color: #1b1e24;
        color: #d6dae2;
        border: 1px solid transparent;
        border-radius: 10px;
        font-weight: 600;
    }

    QToolButton#SidebarAppButton:hover, QToolButton#SidebarActionButton:hover {
        background-color: #252a33;
    }

    QToolButton#SidebarAppButton:checked, QToolButton#SidebarActionButton:checked {
        background-color: #293242;
        border: 1px solid #4ea1ff;
        color: #ffffff;
    }

    QTabBar#ZenTabBar::tab {
        background-color: transparent;
        color: #9aa4b6;
        border: 1px solid transparent;
        border-radius: 9px;
        padding: 6px 12px;
        margin-right: 4px;
        min-width: 110px;
    }

    QTabBar#ZenTabBar::tab:selected {
        background-color: #262c38;
        color: #ffffff;
        border: 1px solid #3f6ca8;
    }

    QTabBar#ZenTabBar::tab:hover:!selected {
        background-color: #1f232c;
    }

    QToolButton#NavButton, QToolButton#NewTabButton, QToolButton#TabActionsButton {
        background-color: #1c1f26;
        border: 1px solid #262b34;
        border-radius: 8px;
        padding: 4px;
    }

    QToolButton#ContainerPill {
        background-color: #1b212d;
        border: 1px solid #2d3748;
        border-radius: 9px;
        padding: 4px 10px;
        color: #dbeafe;
        font-weight: 600;
        font-size: 12px;
    }

    QToolButton#ContainerPill:hover {
        background-color: #252d3d;
    }

    QToolButton#NavButton:checked {
        background-color: #26354a;
        border-color: #4ea1ff;
    }

    QLineEdit#UrlBar {
        background-color: #1c1f26;
        border: 1px solid #2a303b;
        border-radius: 10px;
        padding: 6px 12px;
        color: #f0f2f5;
    }

    QLineEdit#UrlBar:focus {
        border-color: #4ea1ff;
    }

    QWidget#RightPanel {
        background-color: #181b20;
        border-left: 1px solid #232730;
    }

    QMenuBar {
        background-color: #101216;
        color: #d6dae2;
        border-bottom: 1px solid #232730;
    }

    QMenuBar::item:selected, QMenu::item:selected {
        background-color: #26354a;
        color: #ffffff;
    }

    QMenu {
        background-color: #181b20;
        border: 1px solid #2a303b;
    }
)";

const char* kLightStylesheet = R"(
    QMainWindow, QWidget {
        background-color: #f4f6f9;
        color: #1e2430;
        font-family: "Inter", "Noto Sans", "Ubuntu", "Cantarell", "DejaVu Sans", "Liberation Sans", "Segoe UI", sans-serif;
        font-size: 14px;
    }

    QWidget#AppSidebar {
        background-color: #e8ecf2;
        border-right: 1px solid #d0d7e2;
    }

    QToolButton#SidebarAppButton, QToolButton#SidebarActionButton {
        background-color: #ffffff;
        color: #1e2430;
        border: 1px solid #d5dce6;
        border-radius: 10px;
        font-weight: 600;
    }

    QToolButton#SidebarAppButton:hover, QToolButton#SidebarActionButton:hover {
        background-color: #eef2f8;
    }

    QToolButton#SidebarAppButton:checked, QToolButton#SidebarActionButton:checked {
        background-color: #dbeafe;
        border: 1px solid #2563eb;
        color: #1d4ed8;
    }

    QTabBar#ZenTabBar::tab {
        background-color: transparent;
        color: #475569;
        border: 1px solid transparent;
        border-radius: 9px;
        padding: 6px 12px;
        margin-right: 4px;
        min-width: 110px;
    }

    QTabBar#ZenTabBar::tab:selected {
        background-color: #ffffff;
        color: #0f172a;
        border: 1px solid #93c5fd;
    }

    QTabBar#ZenTabBar::tab:hover:!selected {
        background-color: #e4e9f2;
    }

    QToolButton#NavButton, QToolButton#NewTabButton, QToolButton#TabActionsButton {
        background-color: #ffffff;
        border: 1px solid #d0d7e2;
        border-radius: 8px;
        padding: 4px;
        color: #1e2430;
    }

    QToolButton#ContainerPill {
        background-color: #e2e8f0;
        border: 1px solid #cbd5e1;
        border-radius: 9px;
        padding: 4px 10px;
        color: #1e293b;
        font-weight: 600;
        font-size: 12px;
    }

    QToolButton#ContainerPill:hover {
        background-color: #dbeafe;
    }

    QToolButton#NavButton:checked {
        background-color: #dbeafe;
        border-color: #2563eb;
    }

    QLineEdit#UrlBar {
        background-color: #ffffff;
        border: 1px solid #cbd5e1;
        border-radius: 10px;
        padding: 6px 12px;
        color: #0f172a;
    }

    QLineEdit#UrlBar:focus {
        border-color: #2563eb;
    }

    QWidget#RightPanel {
        background-color: #ffffff;
        border-left: 1px solid #d0d7e2;
    }

    QMenuBar {
        background-color: #eef2f7;
        color: #1e2430;
        border-bottom: 1px solid #d0d7e2;
    }

    QMenuBar::item:selected, QMenu::item:selected {
        background-color: #dbeafe;
        color: #1e2430;
    }

    QMenu {
        background-color: #ffffff;
        border: 1px solid #cbd5e1;
    }
)";

} // namespace

bool Theme::isLight(const QString& themeName)
{
    return themeName.trimmed().toLower() == QLatin1String("light");
}

QString Theme::stylesheet(const QString& themeName)
{
    return isLight(themeName)
        ? QString::fromUtf8(kLightStylesheet)
        : QString::fromUtf8(kDarkStylesheet);
}

void Theme::apply(QApplication* app, const QString& themeName)
{
    if (!app) {
        return;
    }

    const bool light = isLight(themeName);
    QPalette pal;
    if (light) {
        pal.setColor(QPalette::Window, QColor(QStringLiteral("#f4f6f9")));
        pal.setColor(QPalette::WindowText, QColor(QStringLiteral("#1e2430")));
        pal.setColor(QPalette::Base, QColor(QStringLiteral("#ffffff")));
        pal.setColor(QPalette::AlternateBase, QColor(QStringLiteral("#e8ecf2")));
        pal.setColor(QPalette::Text, QColor(QStringLiteral("#1e2430")));
        pal.setColor(QPalette::Button, QColor(QStringLiteral("#ffffff")));
        pal.setColor(QPalette::ButtonText, QColor(QStringLiteral("#1e2430")));
        pal.setColor(QPalette::Highlight, QColor(QStringLiteral("#2563eb")));
        pal.setColor(QPalette::HighlightedText, QColor(QStringLiteral("#ffffff")));
    } else {
        pal.setColor(QPalette::Window, QColor(QStringLiteral("#14161a")));
        pal.setColor(QPalette::WindowText, QColor(QStringLiteral("#e6e8ec")));
        pal.setColor(QPalette::Base, QColor(QStringLiteral("#1c1f26")));
        pal.setColor(QPalette::AlternateBase, QColor(QStringLiteral("#202124")));
        pal.setColor(QPalette::Text, QColor(QStringLiteral("#e6e8ec")));
        pal.setColor(QPalette::Button, QColor(QStringLiteral("#1b1e24")));
        pal.setColor(QPalette::ButtonText, QColor(QStringLiteral("#d6dae2")));
        pal.setColor(QPalette::Highlight, QColor(QStringLiteral("#4ea1ff")));
        pal.setColor(QPalette::HighlightedText, QColor(QStringLiteral("#ffffff")));
    }
    app->setPalette(pal);
    app->setStyleSheet(stylesheet(themeName));

#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    if (auto* hints = QGuiApplication::styleHints()) {
        hints->setColorScheme(light ? Qt::ColorScheme::Light : Qt::ColorScheme::Dark);
    }
#endif
}
