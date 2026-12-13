#include "RightQuickDock.h"

#include "I18n.h"

#include <QAction>
#include <QEnterEvent>
#include <QMenu>
#include <QToolButton>
#include <QVBoxLayout>

RightQuickDock::RightQuickDock(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("AppSidebar"));
    setFixedWidth(48);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(4, 10, 4, 10);
    root->setSpacing(6);

    m_appsLayout = new QVBoxLayout();
    m_appsLayout->setSpacing(6);
    root->addLayout(m_appsLayout);

    root->addStretch(1);

    m_addBtn = new QToolButton(this);
    m_addBtn->setObjectName(QStringLiteral("SidebarActionButton"));
    m_addBtn->setText(QStringLiteral("+"));
    m_addBtn->setToolTip(I18n::tr("Gyorslink / alkalmazás hozzáadása (konténerfüggetlen)", "Add quick link / app (container-independent)"));
    m_addBtn->setFixedSize(36, 34);
    connect(m_addBtn, &QToolButton::clicked, this, &RightQuickDock::addQuickAppRequested);
    root->addWidget(m_addBtn, 0, Qt::AlignHCenter);
}

void RightQuickDock::setDisplayMode(const QString& mode)
{
    const QString m = mode.trimmed().toLower();
    if (m == QLatin1String("never")) {
        m_displayMode = QStringLiteral("never");
        hide();
        return;
    }

    show();
    if (m == QLatin1String("hover")) {
        m_displayMode = QStringLiteral("hover");
        applyCollapsedState(true);
    } else {
        m_displayMode = QStringLiteral("always");
        applyCollapsedState(false);
    }
}

void RightQuickDock::applyCollapsedState(bool collapsed)
{
    setFixedWidth(collapsed ? 6 : 48);
    for (QToolButton* btn : m_buttons) {
        btn->setVisible(!collapsed);
    }
    if (m_addBtn) {
        m_addBtn->setVisible(!collapsed);
    }
}

void RightQuickDock::enterEvent(QEnterEvent* event)
{
    if (m_displayMode == QLatin1String("hover")) {
        applyCollapsedState(false);
    }
    QWidget::enterEvent(event);
}

void RightQuickDock::leaveEvent(QEvent* event)
{
    if (m_displayMode == QLatin1String("hover")) {
        applyCollapsedState(true);
    }
    QWidget::leaveEvent(event);
}

void RightQuickDock::setQuickApps(const QList<QuickAppItem>& apps)
{
    m_apps = apps;
    rebuildButtons();
}

void RightQuickDock::addQuickApp(const QuickAppItem& app)
{
    m_apps.append(app);
    rebuildButtons();
}

void RightQuickDock::rebuildButtons()
{
    for (QToolButton* btn : m_buttons) {
        m_appsLayout->removeWidget(btn);
        btn->deleteLater();
    }
    m_buttons.clear();

    const bool collapsed = (m_displayMode == QLatin1String("hover") && width() < 20);
    for (const QuickAppItem& app : m_apps) {
        auto* btn = new QToolButton(this);
        btn->setObjectName(QStringLiteral("SidebarAppButton"));
        btn->setFixedSize(36, 36);
        btn->setContextMenuPolicy(Qt::CustomContextMenu);
        btn->setText(app.icon.isEmpty() ? app.title.left(2).toUpper() : app.icon);
        btn->setToolTip(QStringLiteral("%1\n%2").arg(app.title, app.url.toString()));
        btn->setVisible(!collapsed);

        connect(btn, &QToolButton::clicked, this, [this, app]() {
            emit quickAppActivated(app);
        });

        connect(btn, &QToolButton::customContextMenuRequested, this, [this, btn, id = app.id](const QPoint& pos) {
            QMenu menu(this);
            QAction* delAct = menu.addAction(I18n::tr("Eltávolítás", "Remove"));
            if (menu.exec(btn->mapToGlobal(pos)) == delAct) {
                for (int i = 0; i < m_apps.size(); ++i) {
                    if (m_apps.at(i).id == id) {
                        m_apps.removeAt(i);
                        break;
                    }
                }
                rebuildButtons();
                emit quickAppRemoved(id);
            }
        });

        m_buttons.append(btn);
        m_appsLayout->addWidget(btn, 0, Qt::AlignHCenter);
    }
}
