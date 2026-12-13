#include "TabSearchPopup.h"

#include "I18n.h"

#include <QApplication>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPalette>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QToolButton>
#include <QVBoxLayout>

TabSearchPopup::TabSearchPopup(const QList<TabHubOpenEntry>& openTabs,
                               const QList<TabHubClosedEntry>& closedTabs,
                               bool verticalTabsActive,
                               QWidget* parent)
    : QDialog(parent)
    , m_openTabs(openTabs)
    , m_closedTabs(closedTabs)
    , m_verticalTabsActive(verticalTabsActive)
{
    setWindowFlags(Qt::Popup | Qt::FramelessWindowHint);
    setMinimumWidth(400);
    setMaximumWidth(440);
    setMaximumHeight(580);

    const bool light = qApp->palette().color(QPalette::Window).lightness() > 128;
    const QString bgCol = light ? QStringLiteral("#ffffff") : QStringLiteral("#1f2229");
    const QString cardCol = light ? QStringLiteral("#f1f5f9") : QStringLiteral("#282c35");
    const QString hoverCol = light ? QStringLiteral("#e2e8f0") : QStringLiteral("#323744");
    const QString borderCol = light ? QStringLiteral("#cbd5e1") : QStringLiteral("#353b48");
    const QString textCol = light ? QColor(QStringLiteral("#0f172a")).name() : QStringLiteral("#f1f5f9");
    const QString mutedCol = light ? QStringLiteral("#64748b") : QStringLiteral("#9aa3b4");

    setStyleSheet(QStringLiteral(
        "QDialog { background-color: %1; border: 1px solid %2; border-radius: 14px; }"
        "QPushButton#ActionBtn { background: transparent; border: none; border-radius: 8px; padding: 7px 10px; text-align: left; color: %3; font-weight: 500; }"
        "QPushButton#ActionBtn:hover { background-color: %4; }"
        "QPushButton#ChipBtn { background-color: %5; border: 1px solid %2; border-radius: 7px; padding: 4px 8px; color: %3; font-size: 12px; }"
        "QPushButton#ChipBtn:hover { background-color: %4; }"
        "QPushButton#SectionHdr { background-color: %5; border: none; border-radius: 8px; padding: 6px 10px; text-align: left; color: %3; font-weight: 600; }"
        "QPushButton#SectionHdr:hover { background-color: %4; }"
    ).arg(bgCol, borderCol, textCol, hoverCol, cardCol));

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(10, 10, 10, 10);
    root->setSpacing(6);

    // 1. Edge Top Quick Actions
    auto* vertBtn = new QPushButton(
        m_verticalTabsActive
            ? I18n::tr("◫  Vízszintes fülek visszaállítása", "◫  Switch to horizontal tabs")
            : I18n::tr("◫  Függőleges lapok bekapcsolása", "◫  Turn on vertical tabs"),
        this
    );
    vertBtn->setObjectName(QStringLiteral("ActionBtn"));
    connect(vertBtn, &QPushButton::clicked, this, [this]() {
        accept();
        emit toggleVerticalTabsRequested();
    });
    root->addWidget(vertBtn);

    auto* orgToggleBtn = new QPushButton(
        I18n::tr("✨  A lapok rendszerezése", "✨  Organize tabs"),
        this
    );
    orgToggleBtn->setObjectName(QStringLiteral("ActionBtn"));
    root->addWidget(orgToggleBtn);

    m_organizeRow = new QWidget(this);
    auto* orgLayout = new QHBoxLayout(m_organizeRow);
    orgLayout->setContentsMargins(8, 2, 8, 4);
    orgLayout->setSpacing(6);

    auto* dupBtn = new QPushButton(I18n::tr("Duplikáltak törlése", "Close duplicates"), m_organizeRow);
    dupBtn->setObjectName(QStringLiteral("ChipBtn"));
    connect(dupBtn, &QPushButton::clicked, this, [this]() {
        accept();
        emit closeDuplicateTabsRequested();
    });

    auto* sortBtn = new QPushButton(I18n::tr("Domain sorrend", "Sort by domain"), m_organizeRow);
    sortBtn->setObjectName(QStringLiteral("ChipBtn"));
    connect(sortBtn, &QPushButton::clicked, this, [this]() {
        accept();
        emit sortTabsByDomainRequested();
    });

    auto* sleepBtn = new QPushButton(I18n::tr("💤 Altatás most", "💤 Sleep now"), m_organizeRow);
    sleepBtn->setObjectName(QStringLiteral("ChipBtn"));
    connect(sleepBtn, &QPushButton::clicked, this, [this]() {
        accept();
        emit sleepInactiveNowRequested();
    });

    orgLayout->addWidget(dupBtn);
    orgLayout->addWidget(sortBtn);
    orgLayout->addWidget(sleepBtn);
    m_organizeRow->hide();
    root->addWidget(m_organizeRow);

    connect(orgToggleBtn, &QPushButton::clicked, this, [this]() {
        m_organizeRow->setVisible(!m_organizeRow->isVisible());
        adjustSize();
    });

    auto* sep = new QFrame(this);
    sep->setFrameShape(QFrame::HLine);
    sep->setStyleSheet(QStringLiteral("color: %1;").arg(borderCol));
    root->addWidget(sep);

    // 2. Brave + Edge Search Box
    auto* searchFrame = new QFrame(this);
    searchFrame->setStyleSheet(QStringLiteral(
        "QFrame { background-color: %1; border: 1px solid %2; border-radius: 9px; }"
    ).arg(cardCol, borderCol));
    auto* searchRow = new QHBoxLayout(searchFrame);
    searchRow->setContentsMargins(10, 5, 10, 5);
    searchRow->setSpacing(6);

    auto* magLbl = new QLabel(QStringLiteral("🔍"), searchFrame);
    magLbl->setStyleSheet(QStringLiteral("border: none; background: transparent;"));
    m_searchEdit = new QLineEdit(searchFrame);
    m_searchEdit->setStyleSheet(QStringLiteral("border: none; background: transparent; color: %1;").arg(textCol));
    m_searchEdit->setPlaceholderText(I18n::tr("Keresés a lapokon...", "Search tabs..."));
    m_searchEdit->installEventFilter(this);

    auto* shortcutHint = new QLabel(QStringLiteral("Ctrl+Shift+A"), searchFrame);
    shortcutHint->setStyleSheet(QStringLiteral("border: none; background: transparent; color: %1; font-size: 11px;").arg(mutedCol));

    searchRow->addWidget(magLbl);
    searchRow->addWidget(m_searchEdit, 1);
    searchRow->addWidget(shortcutHint);
    root->addWidget(searchFrame);

    // 3. Scrollable sections
    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setStyleSheet(QStringLiteral("QScrollArea, QWidget#ScrollBody { background: transparent; }"));

    auto* body = new QWidget(scroll);
    body->setObjectName(QStringLiteral("ScrollBody"));
    auto* bodyLayout = new QVBoxLayout(body);
    bodyLayout->setContentsMargins(0, 2, 0, 2);
    bodyLayout->setSpacing(6);

    m_openHeaderBtn = new QPushButton(this);
    m_openHeaderBtn->setObjectName(QStringLiteral("SectionHdr"));
    connect(m_openHeaderBtn, &QPushButton::clicked, this, [this]() {
        m_openExpanded = !m_openExpanded;
        updateSectionVisibility();
    });
    bodyLayout->addWidget(m_openHeaderBtn);

    m_openListContainer = new QWidget(body);
    m_openListLayout = new QVBoxLayout(m_openListContainer);
    m_openListLayout->setContentsMargins(0, 0, 0, 0);
    m_openListLayout->setSpacing(3);
    bodyLayout->addWidget(m_openListContainer);

    m_closedHeaderBtn = new QPushButton(this);
    m_closedHeaderBtn->setObjectName(QStringLiteral("SectionHdr"));
    connect(m_closedHeaderBtn, &QPushButton::clicked, this, [this]() {
        m_closedExpanded = !m_closedExpanded;
        updateSectionVisibility();
    });
    bodyLayout->addWidget(m_closedHeaderBtn);

    m_closedListContainer = new QWidget(body);
    m_closedListLayout = new QVBoxLayout(m_closedListContainer);
    m_closedListLayout->setContentsMargins(0, 0, 0, 0);
    m_closedListLayout->setSpacing(3);
    bodyLayout->addWidget(m_closedListContainer);

    bodyLayout->addStretch(1);
    scroll->setWidget(body);
    root->addWidget(scroll, 1);

    connect(m_searchEdit, &QLineEdit::textChanged, this, [this]() {
        rebuildLists();
    });

    rebuildLists();
    m_searchEdit->setFocus();
}

void TabSearchPopup::setAnchorPoint(const QPoint& globalBottomLeft)
{
    adjustSize();
    resize(420, qMin(560, sizeHint().height() + 40));

    QPoint pos = globalBottomLeft;
    if (QScreen* scr = QGuiApplication::screenAt(globalBottomLeft)) {
        const QRect avail = scr->availableGeometry();
        if (pos.x() + width() > avail.right()) {
            pos.setX(avail.right() - width() - 8);
        }
        if (pos.y() + height() > avail.bottom()) {
            pos.setY(avail.bottom() - height() - 8);
        }
        pos.setX(qMax(avail.left() + 8, pos.x()));
        pos.setY(qMax(avail.top() + 8, pos.y()));
    }
    move(pos);
}

bool TabSearchPopup::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_searchEdit && event->type() == QEvent::KeyPress) {
        auto* ke = static_cast<QKeyEvent*>(event);
        if (ke->key() == Qt::Key_Escape) {
            reject();
            return true;
        }
        if (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) {
            for (int i = 0; i < m_openListLayout->count(); ++i) {
                if (auto* w = m_openListLayout->itemAt(i)->widget()) {
                    const int idx = w->property("tabGlobalIndex").toInt();
                    accept();
                    emit focusTabRequested(idx);
                    return true;
                }
            }
        }
    }
    return QDialog::eventFilter(watched, event);
}

void TabSearchPopup::updateSectionVisibility()
{
    m_openListContainer->setVisible(m_openExpanded);
    m_closedListContainer->setVisible(m_closedExpanded);
    m_openHeaderBtn->setText(QStringLiteral("%1  %2 (%3)")
        .arg(m_openExpanded ? QStringLiteral("▾") : QStringLiteral("▸"),
             I18n::tr("Megnyitott lapok", "Open tabs"))
        .arg(m_openListLayout->count()));
    m_closedHeaderBtn->setText(QStringLiteral("%1  %2 (%3)")
        .arg(m_closedExpanded ? QStringLiteral("▾") : QStringLiteral("▸"),
             I18n::tr("Legutóbb bezárt", "Recently closed"))
        .arg(m_closedListLayout->count()));
}

void TabSearchPopup::rebuildLists()
{
    auto clearLayout = [](QVBoxLayout* lay) {
        while (lay->count() > 0) {
            QLayoutItem* it = lay->takeAt(0);
            if (it->widget()) {
                it->widget()->deleteLater();
            }
            delete it;
        }
    };
    clearLayout(m_openListLayout);
    clearLayout(m_closedListLayout);

    const bool light = qApp->palette().color(QPalette::Window).lightness() > 128;
    const QString rowActiveBg = light ? QStringLiteral("#dbeafe") : QStringLiteral("#2d3240");
    const QString rowHoverBg = light ? QStringLiteral("#eef2f8") : QStringLiteral("#272b35");
    const QString iconBoxBg = light ? QStringLiteral("#e2e8f0") : QStringLiteral("#17191f");
    const QString titleCol = light ? QStringLiteral("#0f172a") : QStringLiteral("#f1f5f9");
    const QString subCol = light ? QStringLiteral("#64748b") : QStringLiteral("#94a3b8");

    const QString query = m_searchEdit->text().trimmed().toLower();

    // Build Brave-style 2-line Open Tab rows
    for (const TabHubOpenEntry& entry : m_openTabs) {
        const QString hay = QStringLiteral("%1 %2 %3 %4").arg(entry.title, entry.urlString, entry.host, entry.containerId).toLower();
        if (!query.isEmpty() && !hay.contains(query)) {
            continue;
        }

        auto* row = new QFrame(m_openListContainer);
        row->setProperty("tabGlobalIndex", entry.globalIndex);
        row->setStyleSheet(QStringLiteral(
            "QFrame { background-color: %1; border-radius: 9px; }"
            "QFrame:hover { background-color: %2; }"
        ).arg(entry.isActive ? rowActiveBg : QStringLiteral("transparent"), rowHoverBg));
        auto* hbox = new QHBoxLayout(row);
        hbox->setContentsMargins(8, 6, 6, 6);
        hbox->setSpacing(10);

        auto* iconLbl = new QLabel(row);
        iconLbl->setFixedSize(28, 28);
        iconLbl->setAlignment(Qt::AlignCenter);
        iconLbl->setStyleSheet(QStringLiteral("background-color: %1; border-radius: 7px; font-size: 14px;").arg(iconBoxBg));
        if (!entry.icon.isNull()) {
            iconLbl->setPixmap(entry.icon.pixmap(18, 18));
        } else {
            iconLbl->setText(QStringLiteral("🌐"));
        }

        QString flags;
        if (entry.isPinned) flags += QStringLiteral("📌 ");
        if (entry.isMuted) flags += QStringLiteral("🔇 ");
        if (entry.isSleeping) flags += QStringLiteral("💤 ");

        auto* textBtn = new QPushButton(row);
        textBtn->setFlat(true);
        textBtn->setCursor(Qt::PointingHandCursor);
        textBtn->setStyleSheet(QStringLiteral("QPushButton { border: none; background: transparent; text-align: left; padding: 0; }"));
        auto* textLay = new QVBoxLayout(textBtn);
        textLay->setContentsMargins(0, 0, 0, 0);
        textLay->setSpacing(1);

        auto* titleLbl = new QLabel(flags + entry.title, textBtn);
        titleLbl->setStyleSheet(QStringLiteral("color: %1; font-weight: 600; font-size: 13px; background: transparent;").arg(titleCol));
        const QString displayHost = entry.host.isEmpty() ? entry.urlString : entry.host;
        const QString subText = QStringLiteral("%1  •  %2  [%3]").arg(displayHost, entry.ageText, entry.containerId);
        auto* subLbl = new QLabel(subText, textBtn);
        subLbl->setStyleSheet(QStringLiteral("color: %1; font-size: 11px; background: transparent;").arg(subCol));

        textLay->addWidget(titleLbl);
        textLay->addWidget(subLbl);

        connect(textBtn, &QPushButton::clicked, this, [this, idx = entry.globalIndex]() {
            accept();
            emit focusTabRequested(idx);
        });

        hbox->addWidget(iconLbl);
        hbox->addWidget(textBtn, 1);

        if (!entry.isPinned) {
            auto* closeBtn = new QToolButton(row);
            closeBtn->setText(QStringLiteral("✕"));
            closeBtn->setToolTip(I18n::tr("Fül bezárása", "Close tab"));
            closeBtn->setFixedSize(24, 24);
            closeBtn->setStyleSheet(QStringLiteral(
                "QToolButton { border: none; border-radius: 6px; color: %1; background: transparent; }"
                "QToolButton:hover { background-color: rgba(239,68,68,0.22); color: #ef4444; }"
            ).arg(subCol));
            connect(closeBtn, &QToolButton::clicked, this, [this, idx = entry.globalIndex]() {
                accept();
                emit closeTabRequested(idx);
            });
            hbox->addWidget(closeBtn);
        }

        m_openListLayout->addWidget(row);
    }

    // Build Recently Closed list (Edge style)
    for (int i = m_closedTabs.size() - 1; i >= 0; --i) {
        const TabHubClosedEntry& c = m_closedTabs.at(i);
        const QString hay = QStringLiteral("%1 %2 %3").arg(c.title, c.urlString, c.containerId).toLower();
        if (!query.isEmpty() && !hay.contains(query)) {
            continue;
        }

        auto* btn = new QPushButton(QStringLiteral("↺  %1  —  %2").arg(c.title, c.urlString), m_closedListContainer);
        btn->setObjectName(QStringLiteral("ActionBtn"));
        btn->setCursor(Qt::PointingHandCursor);
        btn->setToolTip(c.urlString);
        connect(btn, &QPushButton::clicked, this, [this, ci = c.closedIndex]() {
            accept();
            emit reopenClosedRequested(ci);
        });
        m_closedListLayout->addWidget(btn);
    }

    updateSectionVisibility();
}
