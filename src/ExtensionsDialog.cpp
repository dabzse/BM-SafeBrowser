#include "ExtensionsDialog.h"

#include "PortablePaths.h"
#include "WebExtensionBridge.h"

#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QUrl>
#include <QVBoxLayout>

ExtensionsDialog::ExtensionsDialog(QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("Bővítmények és Kiegészítők (Portable)"));
    resize(560, 380);

    auto* root = new QVBoxLayout(this);

    auto* info = new QLabel(
        QStringLiteral("Portable mappák:\n• %1 (.js UserScriptek, .crx csomagok)\n• %2 (.xpi / egyedi modulok)")
            .arg(PortablePaths::extensionsDir(), PortablePaths::pluginsDir()),
        this
    );
    info->setWordWrap(true);
    info->setStyleSheet(QStringLiteral("color: #8fa1b3; font-size: 13px;"));
    root->addWidget(info);

    m_list = new QListWidget(this);
    root->addWidget(m_list, 1);

    auto* note = new QLabel(
        QStringLiteral("Megjegyzés: a .js UserScriptek közvetlenül futtathatók QWebEngineScript rétegen; "
                       "a .crx / .xpi csomagok teljes WebExtension-hídja külön fázisban készül."),
        this
    );
    note->setWordWrap(true);
    note->setStyleSheet(QStringLiteral("color: #aab2c0; font-size: 13px;"));
    root->addWidget(note);

    auto* buttonsRow = new QHBoxLayout();
    auto* openDirBtn = new QPushButton(QStringLiteral("Bővítmények mappa megnyitása"), this);
    auto* refreshBtn = new QPushButton(QStringLiteral("Frissítés"), this);
    connect(openDirBtn, &QPushButton::clicked, this, &ExtensionsDialog::openExtensionsFolder);
    connect(refreshBtn, &QPushButton::clicked, this, &ExtensionsDialog::refreshList);

    buttonsRow->addWidget(openDirBtn);
    buttonsRow->addWidget(refreshBtn);
    buttonsRow->addStretch(1);
    root->addLayout(buttonsRow);

    auto* closeBox = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(closeBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(closeBox);

    refreshList();
}

void ExtensionsDialog::refreshList()
{
    m_list->clear();
    const QStringList filters = {
        QStringLiteral("*.js"),
        QStringLiteral("*.crx"),
        QStringLiteral("*.xpi"),
        QStringLiteral("*.zip")
    };

    auto scanDir = [this, &filters](const QString& dirPath, const QString& tag) {
        QDir dir(dirPath);
        if (!dir.exists()) {
            return;
        }
        const QStringList entries = dir.entryList(filters, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QString& name : entries) {
            m_list->addItem(QStringLiteral("[%1] %2").arg(tag, name));
        }
    };

    scanDir(PortablePaths::extensionsDir(), QStringLiteral("extensions"));
    scanDir(PortablePaths::pluginsDir(), QStringLiteral("plugins"));

    QList<LoadedExtensionInfo> webExts;
    WebExtensionBridge::buildContentScripts(&webExts);
    for (const LoadedExtensionInfo& ext : webExts) {
        m_list->addItem(QStringLiteral("[WebExt] %1 v%2 (%3 content script)")
            .arg(ext.name, ext.version)
            .arg(ext.scriptCount));
    }

    if (m_list->count() == 0) {
        m_list->addItem(QStringLiteral("Nincs telepített bővítmény az extensions/ vagy plugins/ mappában."));
    }
}

void ExtensionsDialog::openExtensionsFolder()
{
    PortablePaths::ensureDirectories();
    QDesktopServices::openUrl(QUrl::fromLocalFile(PortablePaths::extensionsDir()));
}
