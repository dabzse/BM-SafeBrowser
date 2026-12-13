#include "AppSidebar.h"

#include "I18n.h"
#include "PortablePaths.h"

#include <QAction>
#include <QApplication>
#include <QButtonGroup>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QIcon>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

AppSidebar::AppSidebar(QWidget* parent)
    : QWidget(parent)
    , m_buttonGroup(new QButtonGroup(this))
{
    setObjectName(QStringLiteral("AppSidebar"));
    setFixedWidth(60);
    setAcceptDrops(true);
    m_buttonGroup->setExclusive(true);

    m_hoverTimer = new QTimer(this);
    m_hoverTimer->setSingleShot(true);
    m_hoverTimer->setInterval(380);
    connect(m_hoverTimer, &QTimer::timeout, this, [this]() {
        if (!m_hoveredButton || !m_hoveredButton->underMouse()) {
            return;
        }
        const QPoint anchor = m_hoveredButton->mapToGlobal(QPoint(m_hoveredButton->width() + 8, 0));
        const QString containerId = m_hoveredButton->property("containerId").toString();
        if (!containerId.isEmpty()) {
            emit containerPreviewRequested(containerId, anchor);
            return;
        }
        const QString pinnedId = m_hoveredButton->property("pinnedId").toString();
        if (!pinnedId.isEmpty()) {
            emit pinnedAppPreviewRequested(pinnedId, anchor);
        }
    });

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(6, 10, 6, 10);
    rootLayout->setSpacing(6);

    // 1. Top Section: Containers (max 5)
    m_appsLayout = new QVBoxLayout();
    m_appsLayout->setSpacing(6);
    rootLayout->addLayout(m_appsLayout);

    // Separator between Containers and Container-bound Pinned Apps
    auto* containerSep = new QFrame(this);
    containerSep->setFrameShape(QFrame::HLine);
    containerSep->setObjectName(QStringLiteral("SidebarSeparator"));
    rootLayout->addWidget(containerSep);

    // 2. Middle Section: Container-bound Pinned Apps (Sidekick / Wavebox)
    m_pinnedLayout = new QVBoxLayout();
    m_pinnedLayout->setSpacing(6);
    rootLayout->addLayout(m_pinnedLayout);

    m_addPinnedBtn = new QToolButton(this);
    m_addPinnedBtn->setObjectName(QStringLiteral("SidebarActionButton"));
    m_addPinnedBtn->setText(QStringLiteral("+App"));
    m_addPinnedBtn->setToolTip(I18n::tr("Alkalmazás rögzítése ehhez a konténerhez", "Pin app to this container"));
    m_addPinnedBtn->setFixedSize(44, 28);
    connect(m_addPinnedBtn, &QToolButton::clicked, this, [this]() {
        emit addPinnedAppRequested(m_activeContainerId);
    });
    rootLayout->addWidget(m_addPinnedBtn, 0, Qt::AlignHCenter);

    rootLayout->addStretch(1);

    auto* bottomSep = new QFrame(this);
    bottomSep->setFrameShape(QFrame::HLine);
    bottomSep->setObjectName(QStringLiteral("SidebarSeparator"));
    rootLayout->addWidget(bottomSep);

    // 3. Bottom Controls (Sidekick + Wavebox utility row)
    m_addBtn = new QToolButton(this);
    m_addBtn->setObjectName(QStringLiteral("SidebarActionButton"));
    m_addBtn->setText(QStringLiteral("+"));
    m_addBtn->setToolTip(I18n::tr("Új konténer hozzáadása (max. 5)", "Add container (max 5)"));
    m_addBtn->setFixedSize(44, 32);
    connect(m_addBtn, &QToolButton::clicked, this, &AppSidebar::addAppRequested);
    rootLayout->addWidget(m_addBtn, 0, Qt::AlignHCenter);

    m_dndBtn = new QToolButton(this);
    m_dndBtn->setObjectName(QStringLiteral("SidebarActionButton"));
    m_dndBtn->setText(QStringLiteral("🔔"));
    m_dndBtn->setCheckable(true);
    m_dndBtn->setToolTip(I18n::tr("Ne zavarjanak / Értesítések és hang némítása", "Do Not Disturb / Mute notifications"));
    m_dndBtn->setFixedSize(44, 32);
    connect(m_dndBtn, &QToolButton::toggled, this, [this](bool checked) {
        m_globalDnd = checked;
        m_dndBtn->setText(checked ? QStringLiteral("🔕") : QStringLiteral("🔔"));
        emit globalDndToggled(checked);
    });
    rootLayout->addWidget(m_dndBtn, 0, Qt::AlignHCenter);

    m_lockBtn = new QToolButton(this);
    m_lockBtn->setObjectName(QStringLiteral("SidebarActionButton"));
    m_lockBtn->setText(QStringLiteral("🔓"));
    m_lockBtn->setToolTip(I18n::tr("Aktív konténer zárolása / feloldása", "Lock / Unlock active container"));
    m_lockBtn->setFixedSize(44, 32);
    connect(m_lockBtn, &QToolButton::clicked, this, [this]() {
        emit containerLockToggled(m_activeContainerId);
    });
    rootLayout->addWidget(m_lockBtn, 0, Qt::AlignHCenter);

    m_compactBtn = new QToolButton(this);
    m_compactBtn->setObjectName(QStringLiteral("SidebarActionButton"));
    m_compactBtn->setText(QStringLiteral("⛶"));
    m_compactBtn->setCheckable(true);
    m_compactBtn->setToolTip(I18n::tr("Kompakt / Zen mód ki/be (Ctrl+Shift+C)", "Toggle Compact / Zen Mode (Ctrl+Shift+C)"));
    m_compactBtn->setFixedSize(44, 32);
    connect(m_compactBtn, &QToolButton::clicked, this, &AppSidebar::compactModeRequested);
    rootLayout->addWidget(m_compactBtn, 0, Qt::AlignHCenter);

    auto* settingsBtn = new QToolButton(this);
    settingsBtn->setObjectName(QStringLiteral("SidebarActionButton"));
    settingsBtn->setText(QStringLiteral("⚙"));
    settingsBtn->setToolTip(I18n::tr("Beállítások", "Settings"));
    settingsBtn->setFixedSize(44, 32);
    connect(settingsBtn, &QToolButton::clicked, this, &AppSidebar::settingsRequested);
    rootLayout->addWidget(settingsBtn, 0, Qt::AlignHCenter);
}

QString AppSidebar::resolveIconPath(const QString& iconName)
{
    if (iconName.isEmpty()) {
        return QString();
    }
    if (QFileInfo::exists(iconName)) {
        return iconName;
    }
    const QStringList candidates = {
        QDir(PortablePaths::iconsDir()).filePath(iconName),
        QDir(PortablePaths::faviconsDir()).filePath(iconName),
        QDir(PortablePaths::dataDir()).filePath(iconName),
        QCoreApplication::applicationDirPath() + QStringLiteral("/resources/icons/") + iconName,
        QStringLiteral("resources/icons/") + iconName,
    };
    for (const QString& p : candidates) {
        if (QFileInfo::exists(p)) {
            return p;
        }
    }
    return QString();
}

QIcon AppSidebar::buildMosaicIcon(const QString& containerId) const
{
    QList<PinnedAppItem> matching;
    for (const PinnedAppItem& app : m_pinnedApps) {
        if (app.containerId == containerId) {
            matching.append(app);
            if (matching.size() == 4) {
                break;
            }
        }
    }
    if (matching.isEmpty()) {
        return QIcon();
    }

    QPixmap canvas(26, 26);
    canvas.fill(Qt::transparent);
    QPainter p(&canvas);
    p.setRenderHint(QPainter::Antialiasing, true);

    static const QPoint offsets[4] = {{1, 1}, {14, 1}, {1, 14}, {14, 14}};
    for (int i = 0; i < matching.size(); ++i) {
        const QRect cell(offsets[i].x(), offsets[i].y(), 11, 11);
        const QString iconPath = resolveIconPath(matching.at(i).icon);
        const QIcon appIcon = iconPath.isEmpty() ? QIcon() : QIcon(iconPath);
        if (!appIcon.isNull()) {
            appIcon.paint(&p, cell);
        } else {
            p.setBrush(QColor(QStringLiteral("#3b4252")));
            p.setPen(Qt::NoPen);
            p.drawRoundedRect(cell, 3, 3);
            p.setPen(Qt::white);
            QFont f = p.font();
            f.setPointSize(6);
            f.setBold(true);
            p.setFont(f);
            p.drawText(cell, Qt::AlignCenter, matching.at(i).title.left(1).toUpper());
        }
    }
    return QIcon(canvas);
}

void AppSidebar::applyButtonVisual(QToolButton* btn, const SidebarAppItem& item)
{
    QIcon loadedIcon;
    if (item.mosaicIcon) {
        loadedIcon = buildMosaicIcon(item.containerId);
    }
    if (loadedIcon.isNull()) {
        const QString iconPath = resolveIconPath(item.icon);
        loadedIcon = iconPath.isEmpty() ? QIcon() : QIcon(iconPath);
    }

    const bool locked = m_lockedContainers.contains(item.containerId);
    QString badge = item.badgeText;
    if (locked) {
        badge = badge.isEmpty() ? QStringLiteral("🔒") : QStringLiteral("🔒%1").arg(badge);
    }

    if (!loadedIcon.isNull() && !loadedIcon.pixmap(QSize(22, 22)).isNull()) {
        btn->setIcon(loadedIcon);
        btn->setIconSize(QSize(24, 24));
        btn->setText(badge);
    } else {
        btn->setIcon(QIcon());
        const QString base = item.icon.isEmpty() ? item.title.left(2).toUpper() : item.icon;
        btn->setText(badge.isEmpty() ? base : QStringLiteral("%1\n%2").arg(base, badge));
    }

    const QString statusSuffix = item.enabled
        ? (locked ? I18n::tr(" [Zárolva]", " [Locked]") : QString())
        : I18n::tr(" [Inaktív]", " [Inactive]");
    btn->setToolTip(QStringLiteral("%1 (%2)%3").arg(item.title, item.containerId, statusSuffix));

    const QString borderCol = item.accentColor.isEmpty() ? QStringLiteral("#4ea1ff") : item.accentColor;
    if (item.enabled) {
        btn->setStyleSheet(QStringLiteral(
            "QToolButton#SidebarAppButton { border-left: 3px solid %1; font-size: 14px; }"
        ).arg(borderCol));
    } else {
        btn->setStyleSheet(QStringLiteral(
            "QToolButton#SidebarAppButton { border-left: 3px solid #444b57; opacity: 0.45; color: #6c7380; font-size: 14px; }"
        ));
    }
}

void AppSidebar::refreshContainerVisualsForId(const QString& containerId)
{
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items.at(i).containerId == containerId && i < m_buttons.size()) {
            applyButtonVisual(m_buttons.at(i), m_items.at(i));
        }
    }
}

void AppSidebar::addApp(const SidebarAppItem& item)
{
    if (m_items.size() >= kMaxWorkspaces) {
        return;
    }

    m_items.append(item);

    auto* btn = new QToolButton(this);
    btn->setObjectName(QStringLiteral("SidebarAppButton"));
    btn->setCheckable(true);
    btn->setFixedSize(44, 42);
    btn->setContextMenuPolicy(Qt::CustomContextMenu);
    btn->setProperty("containerId", item.containerId);
    btn->installEventFilter(this);
    applyButtonVisual(btn, item);

    m_buttonGroup->addButton(btn);
    m_buttons.append(btn);
    m_appsLayout->addWidget(btn, 0, Qt::AlignHCenter);
    m_addBtn->setEnabled(m_items.size() < kMaxWorkspaces);

    const QString appId = item.id;
    connect(btn, &QToolButton::clicked, this, [this, appId]() {
        m_hoverTimer->stop();
        for (const auto& entry : m_items) {
            if (entry.id == appId) {
                if (entry.enabled) {
                    if (QApplication::keyboardModifiers() & Qt::ControlModifier) {
                        emit newTabInAppRequested(entry);
                    } else {
                        emit appActivated(entry);
                    }
                }
                break;
            }
        }
    });

    connect(btn, &QToolButton::customContextMenuRequested, this, [this, btn, appId](const QPoint& pos) {
        m_hoverTimer->stop();
        for (int idx = 0; idx < m_items.size(); ++idx) {
            if (m_items.at(idx).id != appId) {
                continue;
            }
            const SidebarAppItem& entry = m_items.at(idx);
            const bool isDefault = (entry.id == QLatin1String("ws_default") || entry.containerId == QLatin1String("default"));

            QMenu menu(this);
            QAction* previewAction = menu.addAction(I18n::tr("Előnézet és gyorsműveletek...", "Preview & Quick Actions..."));
            QAction* newTabAction = menu.addAction(I18n::tr("Új fül ebben a konténerben", "New Tab in Container"));
            newTabAction->setEnabled(entry.enabled);

            QAction* mosaicAction = menu.addAction(I18n::tr("2×2 app-mozaik ikon", "2×2 app mosaic icon"));
            mosaicAction->setCheckable(true);
            mosaicAction->setChecked(entry.mosaicIcon);

            QAction* lockAction = menu.addAction(m_lockedContainers.contains(entry.containerId)
                ? I18n::tr("🔓 Konténer feloldása", "🔓 Unlock container")
                : I18n::tr("🔒 Konténer zárolása", "🔒 Lock container"));

            QAction* toggleEnableAction = menu.addAction(entry.enabled
                ? I18n::tr("Kikapcsolás / Inaktiválás", "Disable / Deactivate")
                : I18n::tr("Bekapcsolás / Aktiválás", "Enable / Activate"));
            toggleEnableAction->setEnabled(!isDefault);

            QAction* renameAction = menu.addAction(I18n::tr("Átnevezés / Ikon módosítása...", "Rename / Change Icon..."));
            QAction* removeAction = menu.addAction(I18n::tr("Törlés", "Delete"));
            removeAction->setEnabled(!isDefault);

            QAction* chosen = menu.exec(btn->mapToGlobal(pos));
            if (chosen == previewAction) {
                emit containerPreviewRequested(entry.containerId, btn->mapToGlobal(QPoint(btn->width() + 8, 0)));
            } else if (chosen == newTabAction) {
                emit newTabInAppRequested(entry);
            } else if (chosen == mosaicAction) {
                m_items[idx].mosaicIcon = mosaicAction->isChecked();
                applyButtonVisual(btn, m_items.at(idx));
                emit appMosaicChanged(appId, m_items.at(idx).mosaicIcon);
            } else if (chosen == lockAction) {
                emit containerLockToggled(entry.containerId);
            } else if (chosen == toggleEnableAction) {
                const bool nextState = !entry.enabled;
                setAppEnabled(appId, nextState);
                emit appEnabledChanged(appId, nextState);
            } else if (chosen == renameAction) {
                QDialog dlg(this);
                dlg.setWindowTitle(I18n::tr("Konténer szerkesztése", "Edit Container"));
                auto* form = new QFormLayout(&dlg);
                auto* nameEdit = new QLineEdit(entry.title, &dlg);
                auto* iconEdit = new QLineEdit(entry.icon, &dlg);
                iconEdit->setPlaceholderText(QStringLiteral("ws_default.svg / 🏠"));
                form->addRow(I18n::tr("Név:", "Name:"), nameEdit);
                form->addRow(I18n::tr("Ikon:", "Icon:"), iconEdit);
                auto* box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
                connect(box, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
                connect(box, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
                form->addRow(box);
                if (dlg.exec() == QDialog::Accepted && !nameEdit->text().trimmed().isEmpty()) {
                    const QString newTitle = nameEdit->text().trimmed();
                    const QString newIcon = iconEdit->text().trimmed();
                    updateApp(appId, newTitle, newIcon);
                    emit appRenamed(appId, newTitle, newIcon);
                }
            } else if (chosen == removeAction) {
                removeApp(appId);
                emit appRemoved(appId);
            }
            break;
        }
    });
}

void AppSidebar::setAppEnabled(const QString& appId, bool enabled)
{
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items.at(i).id == appId) {
            m_items[i].enabled = enabled;
            if (i < m_buttons.size()) {
                applyButtonVisual(m_buttons.at(i), m_items.at(i));
            }
            break;
        }
    }
}

void AppSidebar::updateApp(const QString& appId, const QString& newTitle, const QString& newIcon)
{
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items.at(i).id == appId) {
            m_items[i].title = newTitle;
            m_items[i].icon = newIcon;
            if (i < m_buttons.size()) {
                applyButtonVisual(m_buttons.at(i), m_items.at(i));
            }
            break;
        }
    }
}

void AppSidebar::removeApp(const QString& appId)
{
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items.at(i).id == appId) {
            m_items.removeAt(i);
            if (i < m_buttons.size()) {
                QToolButton* btn = m_buttons.takeAt(i);
                m_buttonGroup->removeButton(btn);
                m_appsLayout->removeWidget(btn);
                btn->deleteLater();
            }
            break;
        }
    }
    m_addBtn->setEnabled(m_items.size() < kMaxWorkspaces);
}

void AppSidebar::setActiveApp(const QString& appId)
{
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items.at(i).id == appId && i < m_buttons.size()) {
            m_buttons.at(i)->setChecked(true);
            setActiveContainer(m_items.at(i).containerId);
            break;
        }
    }
}

void AppSidebar::setUnreadBadge(const QString& appId, const QString& badgeText)
{
    const QString shown = m_globalDnd ? QString() : badgeText;
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items.at(i).id == appId && i < m_buttons.size()) {
            m_items[i].badgeText = shown;
            applyButtonVisual(m_buttons.at(i), m_items.at(i));
            break;
        }
    }
}

void AppSidebar::setCompactModeChecked(bool checked)
{
    if (m_compactBtn) {
        m_compactBtn->setChecked(checked);
    }
}

void AppSidebar::setGlobalDndChecked(bool checked)
{
    m_globalDnd = checked;
    if (m_dndBtn) {
        m_dndBtn->setChecked(checked);
        m_dndBtn->setText(checked ? QStringLiteral("🔕") : QStringLiteral("🔔"));
    }
}

void AppSidebar::setLockedContainers(const QSet<QString>& lockedIds)
{
    m_lockedContainers = lockedIds;
    for (int i = 0; i < m_items.size() && i < m_buttons.size(); ++i) {
        applyButtonVisual(m_buttons.at(i), m_items.at(i));
    }
    if (m_lockBtn) {
        m_lockBtn->setText(m_lockedContainers.contains(m_activeContainerId)
            ? QStringLiteral("🔒")
            : QStringLiteral("🔓"));
    }
}

void AppSidebar::setPinnedApps(const QList<PinnedAppItem>& apps)
{
    m_pinnedApps = apps;
    rebuildPinnedAppsSection();
    refreshContainerVisualsForId(m_activeContainerId);
}

void AppSidebar::addPinnedApp(const PinnedAppItem& app)
{
    m_pinnedApps.append(app);
    rebuildPinnedAppsSection();
    refreshContainerVisualsForId(app.containerId);
}

void AppSidebar::updatePinnedAppIcon(const QString& pinnedId, const QString& iconPath)
{
    for (int i = 0; i < m_pinnedApps.size(); ++i) {
        if (m_pinnedApps.at(i).id == pinnedId) {
            m_pinnedApps[i].icon = iconPath;
            rebuildPinnedAppsSection();
            refreshContainerVisualsForId(m_pinnedApps.at(i).containerId);
            break;
        }
    }
}

void AppSidebar::setRunningPinnedApps(const QSet<QString>& runningPinnedIds)
{
    if (m_runningPinnedIds == runningPinnedIds) {
        return;
    }
    m_runningPinnedIds = runningPinnedIds;
    for (int i = 0; i < m_pinnedButtons.size(); ++i) {
        QToolButton* btn = m_pinnedButtons.at(i);
        const QString pid = btn->property("pinnedId").toString();
        for (const PinnedAppItem& app : m_pinnedApps) {
            if (app.id == pid) {
                applyPinnedButtonVisual(btn, app);
                break;
            }
        }
    }
}

void AppSidebar::setActiveContainer(const QString& containerId)
{
    if (m_activeContainerId != containerId) {
        m_activeContainerId = containerId;
        rebuildPinnedAppsSection();
    }
    if (m_lockBtn) {
        m_lockBtn->setText(m_lockedContainers.contains(containerId)
            ? QStringLiteral("🔒")
            : QStringLiteral("🔓"));
    }
}

void AppSidebar::applyPinnedButtonVisual(QToolButton* btn, const PinnedAppItem& app)
{
    const bool running = m_runningPinnedIds.contains(app.id);
    const QString iconPath = resolveIconPath(app.icon);
    const QIcon loaded = iconPath.isEmpty() ? QIcon() : QIcon(iconPath);
    if (!loaded.isNull() && !loaded.pixmap(QSize(20, 20)).isNull()) {
        btn->setIcon(loaded);
        btn->setIconSize(QSize(20, 20));
        btn->setText(QString());
    } else {
        btn->setText(app.icon.isEmpty() ? app.title.left(2).toUpper() : app.icon);
    }

    const QString statusNote = running ? I18n::tr("\n● Fut a memóriában (Alt+Katt = Split View)", "\n● Running in memory (Alt+Click = Split View)") : I18n::tr("\n(Alt+Katt = Split View)", "\n(Alt+Click = Split View)");
    btn->setToolTip(QStringLiteral("%1\n%2%3").arg(app.title, app.url.toString(), statusNote));

    if (running) {
        btn->setStyleSheet(QStringLiteral(
            "QToolButton#SidebarAppButton { border-left: 3px solid #22d3ee; }"
        ));
    } else {
        btn->setStyleSheet(QString());
    }
}

void AppSidebar::rebuildPinnedAppsSection()
{
    m_hoverTimer->stop();
    m_hoveredButton = nullptr;

    for (QToolButton* btn : m_pinnedButtons) {
        m_pinnedLayout->removeWidget(btn);
        btn->deleteLater();
    }
    m_pinnedButtons.clear();

    for (const PinnedAppItem& app : m_pinnedApps) {
        if (app.containerId != m_activeContainerId) {
            continue;
        }

        auto* btn = new QToolButton(this);
        btn->setObjectName(QStringLiteral("SidebarAppButton"));
        btn->setFixedSize(40, 36);
        btn->setContextMenuPolicy(Qt::CustomContextMenu);
        btn->setProperty("pinnedId", app.id);
        btn->installEventFilter(this);
        applyPinnedButtonVisual(btn, app);

        connect(btn, &QToolButton::clicked, this, [this, app]() {
            m_hoverTimer->stop();
            if (QApplication::keyboardModifiers() & Qt::AltModifier) {
                emit pinnedAppSplitRequested(app);
            } else {
                emit pinnedAppActivated(app);
            }
        });

        connect(btn, &QToolButton::customContextMenuRequested, this, [this, btn, app](const QPoint& pos) {
            m_hoverTimer->stop();
            QMenu menu(this);
            QAction* previewAct = menu.addAction(I18n::tr("App részletek és előzmények...", "App Drawer & Recent..."));
            QAction* splitAct = menu.addAction(I18n::tr("Megnyitás Split View-ban (Alt+Katt)", "Open in Split View (Alt+Click)"));
            QAction* delAct = menu.addAction(I18n::tr("Eltávolítás", "Remove"));
            QAction* chosen = menu.exec(btn->mapToGlobal(pos));
            if (chosen == previewAct) {
                emit pinnedAppPreviewRequested(app.id, btn->mapToGlobal(QPoint(btn->width() + 8, 0)));
            } else if (chosen == splitAct) {
                emit pinnedAppSplitRequested(app);
            } else if (chosen == delAct) {
                for (int i = 0; i < m_pinnedApps.size(); ++i) {
                    if (m_pinnedApps.at(i).id == app.id) {
                        m_pinnedApps.removeAt(i);
                        break;
                    }
                }
                rebuildPinnedAppsSection();
                refreshContainerVisualsForId(m_activeContainerId);
                emit pinnedAppRemoved(app.id);
            }
        });

        m_pinnedButtons.append(btn);
        m_pinnedLayout->addWidget(btn, 0, Qt::AlignHCenter);
    }
}

bool AppSidebar::eventFilter(QObject* watched, QEvent* event)
{
    auto* btn = qobject_cast<QToolButton*>(watched);
    if (btn && (m_buttons.contains(btn) || m_pinnedButtons.contains(btn))) {
        if (event->type() == QEvent::Enter) {
            m_hoveredButton = btn;
            m_hoverTimer->start();
        } else if (event->type() == QEvent::Leave) {
            if (m_hoveredButton == btn) {
                m_hoverTimer->stop();
                m_hoveredButton = nullptr;
            }
        } else if (event->type() == QEvent::MouseButtonPress) {
            m_hoverTimer->stop();
        }
    }

    if (btn && m_pinnedButtons.contains(btn)) {
        if (event->type() == QEvent::MouseButtonPress) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::LeftButton) {
                m_dragStartPos = me->pos();
            }
        } else if (event->type() == QEvent::MouseMove) {
            auto* me = static_cast<QMouseEvent*>(event);
            if ((me->buttons() & Qt::LeftButton)
                && (me->pos() - m_dragStartPos).manhattanLength() >= QApplication::startDragDistance()) {
                m_hoverTimer->stop();
                const QString pinnedId = btn->property("pinnedId").toString();
                if (!pinnedId.isEmpty()) {
                    auto* mime = new QMimeData();
                    mime->setData(QStringLiteral("application/x-bm-pinned-app-id"), pinnedId.toUtf8());
                    auto* drag = new QDrag(btn);
                    drag->setMimeData(mime);
                    if (!btn->icon().isNull()) {
                        drag->setPixmap(btn->icon().pixmap(24, 24));
                    }
                    drag->exec(Qt::MoveAction);
                    return true;
                }
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

void AppSidebar::dragEnterEvent(QDragEnterEvent* event)
{
    if (event->mimeData()->hasFormat(QStringLiteral("application/x-bm-pinned-app-id"))) {
        event->acceptProposedAction();
    }
}

void AppSidebar::dragMoveEvent(QDragMoveEvent* event)
{
    if (event->mimeData()->hasFormat(QStringLiteral("application/x-bm-pinned-app-id"))) {
        event->acceptProposedAction();
    }
}

void AppSidebar::dropEvent(QDropEvent* event)
{
    if (!event->mimeData()->hasFormat(QStringLiteral("application/x-bm-pinned-app-id"))) {
        return;
    }

    const QString draggedId = QString::fromUtf8(event->mimeData()->data(QStringLiteral("application/x-bm-pinned-app-id")));
    const int dropY = event->position().toPoint().y();

    // Collect indices in m_pinnedApps belonging to the active container
    QList<int> activeGlobalIndices;
    for (int i = 0; i < m_pinnedApps.size(); ++i) {
        if (m_pinnedApps.at(i).containerId == m_activeContainerId) {
            activeGlobalIndices.append(i);
        }
    }

    int draggedGlobalIdx = -1;
    for (int idx : activeGlobalIndices) {
        if (m_pinnedApps.at(idx).id == draggedId) {
            draggedGlobalIdx = idx;
            break;
        }
    }
    if (draggedGlobalIdx < 0 || activeGlobalIndices.size() < 2) {
        return;
    }

    // Find target slot among m_pinnedButtons by Y coordinate
    int targetLocalSlot = activeGlobalIndices.size() - 1;
    for (int b = 0; b < m_pinnedButtons.size(); ++b) {
        const QPoint center = m_pinnedButtons.at(b)->geometry().center();
        if (dropY < center.y()) {
            targetLocalSlot = b;
            break;
        }
    }

    const int targetGlobalIdx = activeGlobalIndices.at(targetLocalSlot);
    if (draggedGlobalIdx != targetGlobalIdx) {
        const PinnedAppItem moved = m_pinnedApps.takeAt(draggedGlobalIdx);
        const int insertIdx = (draggedGlobalIdx < targetGlobalIdx) ? targetGlobalIdx - 1 : targetGlobalIdx;
        m_pinnedApps.insert(qBound(0, insertIdx, m_pinnedApps.size()), moved);
        rebuildPinnedAppsSection();
        refreshContainerVisualsForId(m_activeContainerId);
        emit pinnedAppsReordered();
    }

    event->acceptProposedAction();
}
