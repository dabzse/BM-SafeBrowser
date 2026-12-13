#include "SidebarPreviewPopup.h"

#include "I18n.h"

#include <QApplication>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPushButton>
#include <QScreen>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

QPixmap makeThumbCardPixmap(const PreviewTabCard& card, const QSize& targetSize, bool light)
{
    QPixmap out(targetSize);
    out.fill(Qt::transparent);

    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    QRect r(0, 0, targetSize.width(), targetSize.height());
    p.setPen(QPen(light ? QColor(QStringLiteral("#cbd5e1")) : QColor(QStringLiteral("#3a404e")), 1));
    p.setBrush(light ? QColor(QStringLiteral("#e2e8f0")) : QColor(QStringLiteral("#181b22")));
    p.drawRoundedRect(r.adjusted(0, 0, -1, -1), 10, 10);

    if (!card.thumbnail.isNull()) {
        const QPixmap scaled = card.thumbnail.scaled(targetSize, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        const int sx = qMax(0, (scaled.width() - targetSize.width()) / 2);
        const int sy = 0;
        p.save();
        QPainterPath clip;
        clip.addRoundedRect(r.adjusted(1, 1, -1, -1), 9, 9);
        p.setClipPath(clip);
        p.drawPixmap(0, 0, scaled, sx, sy, targetSize.width(), targetSize.height());
        p.restore();
    } else {
        p.setPen(light ? QColor(QStringLiteral("#475569")) : QColor(QStringLiteral("#94a3b8")));
        p.drawText(r.adjusted(10, 10, -10, -24), Qt::AlignCenter | Qt::TextWordWrap, card.title);
    }

    // Bottom gradient caption bar + corner icon badge (Wavebox style)
    const QRect bar(1, targetSize.height() - 26, targetSize.width() - 2, 25);
    p.fillRect(bar, QColor(12, 14, 18, 175));
    p.setPen(Qt::white);
    QFont f = p.font();
    f.setPointSize(9);
    p.setFont(f);
    const QString caption = (card.isSleeping ? QStringLiteral("💤 ") : QString()) + card.title;
    p.drawText(bar.adjusted(8, 0, -30, 0), Qt::AlignLeft | Qt::AlignVCenter,
               p.fontMetrics().elidedText(caption, Qt::ElideRight, bar.width() - 38));

    if (!card.icon.isNull()) {
        const QRect iconRect(targetSize.width() - 26, targetSize.height() - 23, 20, 20);
        p.setBrush(QColor(30, 34, 44, 220));
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(iconRect, 5, 5);
        card.icon.paint(&p, iconRect.adjusted(2, 2, -2, -2));
    }

    return out;
}

} // namespace

SidebarPreviewPopup::SidebarPreviewPopup(QWidget* parent)
    : QDialog(parent)
{
    setWindowFlags(Qt::Popup | Qt::FramelessWindowHint);
    setMinimumWidth(308);
    setMaximumWidth(328);
}

void SidebarPreviewPopup::clearContent()
{
    if (layout()) {
        QLayoutItem* item = nullptr;
        while ((item = layout()->takeAt(0)) != nullptr) {
            if (item->widget()) {
                item->widget()->deleteLater();
            }
            if (item->layout()) {
                // Child layouts deleted with widgets/parent
            }
            delete item;
        }
        delete layout();
    }
}

void SidebarPreviewPopup::positionAtAnchor(const QPoint& anchorRightTop)
{
    adjustSize();
    QPoint pos = anchorRightTop;
    if (QScreen* scr = QGuiApplication::screenAt(anchorRightTop)) {
        const QRect avail = scr->availableGeometry();
        if (pos.x() + width() > avail.right()) {
            pos.setX(avail.right() - width() - 8);
        }
        if (pos.y() + height() > avail.bottom()) {
            pos.setY(avail.bottom() - height() - 8);
        }
        pos.setY(qMax(avail.top() + 8, pos.y()));
    }
    move(pos);
}

void SidebarPreviewPopup::showForContainer(const ContainerPreviewData& data, const QPoint& anchorRightTop)
{
    clearContent();

    const bool light = qApp->palette().color(QPalette::Window).lightness() > 128;
    const QString bgCol = light ? QStringLiteral("#ffffff") : QStringLiteral("#222328");
    const QString borderCol = light ? QStringLiteral("#cbd5e1") : QStringLiteral("#373a44");
    const QString chipBg = light ? QStringLiteral("#f1f5f9") : QStringLiteral("#2d3038");
    const QString hoverBg = light ? QStringLiteral("#e2e8f0") : QStringLiteral("#383c47");
    const QString textCol = light ? QStringLiteral("#0f172a") : QStringLiteral("#f1f5f9");
    const QString mutedCol = light ? QStringLiteral("#64748b") : QStringLiteral("#9ca3af");

    setStyleSheet(QStringLiteral(
        "QDialog { background-color: %1; border: 1px solid %2; border-radius: 14px; }"
        "QToolButton#HdrIcon { background: transparent; border: none; border-radius: 6px; padding: 4px; color: %3; }"
        "QToolButton#HdrIcon:hover { background-color: %4; }"
        "QPushButton#PillBtn { background-color: %5; border: 1px solid %2; border-radius: 14px; padding: 4px 10px; color: %3; font-size: 12px; }"
        "QPushButton#PillBtn:hover { background-color: %4; }"
        "QPushButton#AppRowBtn { background: transparent; border: none; border-radius: 8px; padding: 5px 8px; text-align: left; color: %3; }"
        "QPushButton#AppRowBtn:hover { background-color: %4; }"
    ).arg(bgCol, borderCol, textCol, hoverBg, chipBg));

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(12, 10, 12, 12);
    root->setSpacing(8);

    // Header: "Konténer" + Title + Sleep / Mute / Settings icons
    auto* hdrRow = new QHBoxLayout();
    auto* titleCol = new QVBoxLayout();
    titleCol->setSpacing(0);
    auto* kindLbl = new QLabel(I18n::tr("Konténer", "Group"), this);
    kindLbl->setStyleSheet(QStringLiteral("color: %1; font-size: 11px; background: transparent;").arg(mutedCol));
    auto* nameLbl = new QLabel(data.title, this);
    nameLbl->setStyleSheet(QStringLiteral("color: %1; font-size: 15px; font-weight: 700; background: transparent;").arg(textCol));
    titleCol->addWidget(kindLbl);
    titleCol->addWidget(nameLbl);

    auto* sleepBtn = new QToolButton(this);
    sleepBtn->setObjectName(QStringLiteral("HdrIcon"));
    sleepBtn->setText(QStringLiteral("🌙"));
    sleepBtn->setToolTip(I18n::tr("Konténer inaktív füleinek altatása", "Sleep container tabs"));
    connect(sleepBtn, &QToolButton::clicked, this, [this, cid = data.containerId]() {
        accept();
        emit sleepContainerRequested(cid);
    });

    auto* muteBtn = new QToolButton(this);
    muteBtn->setObjectName(QStringLiteral("HdrIcon"));
    muteBtn->setText(data.allMuted ? QStringLiteral("🔇") : QStringLiteral("🔊"));
    muteBtn->setToolTip(I18n::tr("Konténer némítása / hang vissza", "Mute / unmute container"));
    connect(muteBtn, &QToolButton::clicked, this, [this, cid = data.containerId]() {
        accept();
        emit toggleMuteContainerRequested(cid);
    });

    auto* gearBtn = new QToolButton(this);
    gearBtn->setObjectName(QStringLiteral("HdrIcon"));
    gearBtn->setText(QStringLiteral("⚙"));
    gearBtn->setToolTip(I18n::tr("Konténer beállításai", "Container settings"));
    connect(gearBtn, &QToolButton::clicked, this, [this, cid = data.containerId]() {
        accept();
        emit editContainerRequested(cid);
    });

    hdrRow->addLayout(titleCol, 1);
    hdrRow->addWidget(sleepBtn);
    hdrRow->addWidget(muteBtn);
    hdrRow->addWidget(gearBtn);
    root->addLayout(hdrRow);

    // Wavebox Live Tab Thumbnails (1 hero + up to 2 secondary side-by-side)
    if (!data.tabs.isEmpty()) {
        const PreviewTabCard& hero = data.tabs.first();
        auto* heroBtn = new QPushButton(this);
        heroBtn->setFlat(true);
        heroBtn->setCursor(Qt::PointingHandCursor);
        heroBtn->setFixedSize(288, 134);
        heroBtn->setStyleSheet(QStringLiteral("QPushButton { border: none; padding: 0; background: transparent; }"));
        heroBtn->setIcon(QIcon(makeThumbCardPixmap(hero, QSize(288, 134), light)));
        heroBtn->setIconSize(QSize(288, 134));
        connect(heroBtn, &QPushButton::clicked, this, [this, idx = hero.globalIndex]() {
            accept();
            emit focusTabRequested(idx);
        });
        root->addWidget(heroBtn);

        if (data.tabs.size() > 1) {
            auto* subRow = new QHBoxLayout();
            subRow->setSpacing(8);
            const int subCount = qMin(2, data.tabs.size() - 1);
            for (int i = 1; i <= subCount; ++i) {
                const PreviewTabCard& card = data.tabs.at(i);
                auto* subBtn = new QPushButton(this);
                subBtn->setFlat(true);
                subBtn->setCursor(Qt::PointingHandCursor);
                subBtn->setFixedSize(140, 82);
                subBtn->setStyleSheet(QStringLiteral("QPushButton { border: none; padding: 0; background: transparent; }"));
                subBtn->setIcon(QIcon(makeThumbCardPixmap(card, QSize(140, 82), light)));
                subBtn->setIconSize(QSize(140, 82));
                connect(subBtn, &QPushButton::clicked, this, [this, idx = card.globalIndex]() {
                    accept();
                    emit focusTabRequested(idx);
                });
                subRow->addWidget(subBtn);
            }
            if (subCount == 1) {
                subRow->addStretch(1);
            }
            root->addLayout(subRow);
        }
    } else {
        auto* emptyLbl = new QLabel(I18n::tr("Nincs nyitott fül ebben a konténerben.", "No open tabs in this container."), this);
        emptyLbl->setStyleSheet(QStringLiteral("color: %1; padding: 12px 4px; font-size: 12px;").arg(mutedCol));
        root->addWidget(emptyLbl);
    }

    // Fast Actions (Wavebox style)
    auto* faLbl = new QLabel(I18n::tr("Gyorsműveletek", "Fast Actions"), this);
    faLbl->setStyleSheet(QStringLiteral("color: %1; font-size: 12px; font-weight: 600;").arg(textCol));
    root->addWidget(faLbl);

    auto* faRow = new QHBoxLayout();
    faRow->setSpacing(6);
    auto* newTabPill = new QPushButton(QStringLiteral("+ ") + I18n::tr("Új fül", "New tab"), this);
    newTabPill->setObjectName(QStringLiteral("PillBtn"));
    connect(newTabPill, &QPushButton::clicked, this, [this, cid = data.containerId]() {
        accept();
        emit newTabInContainerRequested(cid);
    });

    auto* pinHerePill = new QPushButton(QStringLiteral("📌 ") + I18n::tr("Oldal rögzítése", "Pin page"), this);
    pinHerePill->setObjectName(QStringLiteral("PillBtn"));
    connect(pinHerePill, &QPushButton::clicked, this, [this, cid = data.containerId]() {
        accept();
        emit pinCurrentPageToContainerRequested(cid);
    });
    faRow->addWidget(newTabPill);
    faRow->addWidget(pinHerePill);
    faRow->addStretch(1);
    root->addLayout(faRow);

    // Pinned Apps list in this container
    auto* appsSep = new QFrame(this);
    appsSep->setFrameShape(QFrame::HLine);
    appsSep->setStyleSheet(QStringLiteral("color: %1;").arg(borderCol));
    root->addWidget(appsSep);

    auto* appsHdr = new QHBoxLayout();
    auto* appsLbl = new QLabel(I18n::tr("Alkalmazások", "Apps"), this);
    appsLbl->setStyleSheet(QStringLiteral("color: %1; font-size: 12px; font-weight: 600;").arg(textCol));
    auto* addAppBtn = new QToolButton(this);
    addAppBtn->setObjectName(QStringLiteral("HdrIcon"));
    addAppBtn->setText(QStringLiteral("+"));
    connect(addAppBtn, &QToolButton::clicked, this, [this, cid = data.containerId]() {
        accept();
        emit pinCurrentPageToContainerRequested(cid);
    });
    appsHdr->addWidget(appsLbl, 1);
    appsHdr->addWidget(addAppBtn);
    root->addLayout(appsHdr);

    if (data.pinnedApps.isEmpty()) {
        auto* noneLbl = new QLabel(I18n::tr("Még nincs rögzített app.", "No pinned apps yet."), this);
        noneLbl->setStyleSheet(QStringLiteral("color: %1; font-size: 12px;").arg(mutedCol));
        root->addWidget(noneLbl);
    } else {
        for (const PinnedAppItem& app : data.pinnedApps) {
            auto* rowBtn = new QPushButton(QStringLiteral("🌐  %1").arg(app.title), this);
            rowBtn->setObjectName(QStringLiteral("AppRowBtn"));
            rowBtn->setCursor(Qt::PointingHandCursor);
            connect(rowBtn, &QPushButton::clicked, this, [this, app]() {
                accept();
                emit pinnedAppActivated(app);
            });
            root->addWidget(rowBtn);
        }
    }

    positionAtAnchor(anchorRightTop);
    show();
}

void SidebarPreviewPopup::showForPinnedApp(const PinnedAppPreviewData& data, const QPoint& anchorRightTop)
{
    clearContent();

    const bool light = qApp->palette().color(QPalette::Window).lightness() > 128;
    const QString bgCol = light ? QStringLiteral("#ffffff") : QStringLiteral("#1f2126");
    const QString panelBg = light ? QStringLiteral("#f1f5f9") : QStringLiteral("#17191d");
    const QString borderCol = light ? QStringLiteral("#cbd5e1") : QStringLiteral("#343742");
    const QString hoverBg = light ? QStringLiteral("#e2e8f0") : QStringLiteral("#2c303a");
    const QString textCol = light ? QStringLiteral("#0f172a") : QStringLiteral("#f1f5f9");
    const QString mutedCol = light ? QStringLiteral("#64748b") : QStringLiteral("#9ca3af");

    setStyleSheet(QStringLiteral(
        "QDialog { background-color: %1; border: 1px solid %2; border-radius: 14px; }"
        "QToolButton#HdrIcon { background: transparent; border: none; border-radius: 6px; padding: 4px; color: %3; }"
        "QToolButton#HdrIcon:hover { background-color: %4; }"
        "QPushButton#RowBtn { background: transparent; border: none; border-radius: 7px; padding: 6px 8px; text-align: left; color: %3; font-size: 12px; }"
        "QPushButton#RowBtn:hover { background-color: %4; }"
        "QPushButton#CloseAppBtn { background-color: %5; border: 1px solid %2; border-radius: 12px; padding: 5px 12px; color: %3; font-weight: 600; }"
        "QPushButton#CloseAppBtn:hover { background-color: rgba(239,68,68,0.22); border-color: #ef4444; }"
    ).arg(bgCol, borderCol, textCol, hoverBg, panelBg));

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(12, 10, 12, 12);
    root->setSpacing(8);

    // Header: App Name + Notification Mute + Settings
    auto* hdrRow = new QHBoxLayout();
    auto* titleLbl = new QLabel(data.app.title, this);
    titleLbl->setStyleSheet(QStringLiteral("color: %1; font-size: 14px; font-weight: 700;").arg(textCol));

    auto* bellBtn = new QToolButton(this);
    bellBtn->setObjectName(QStringLiteral("HdrIcon"));
    bellBtn->setText(data.isMuted ? QStringLiteral("🔕") : QStringLiteral("🔔"));
    bellBtn->setToolTip(I18n::tr("App értesítések / hang némítása", "Mute / unmute app"));
    connect(bellBtn, &QToolButton::clicked, this, [this, app = data.app]() {
        accept();
        emit toggleMutePinnedAppRequested(app);
    });

    auto* delBtn = new QToolButton(this);
    delBtn->setObjectName(QStringLiteral("HdrIcon"));
    delBtn->setText(QStringLiteral("🗑"));
    delBtn->setToolTip(I18n::tr("App eltávolítása", "Remove pinned app"));
    connect(delBtn, &QToolButton::clicked, this, [this, id = data.app.id]() {
        accept();
        emit removePinnedAppRequested(id);
    });

    hdrRow->addWidget(titleLbl, 1);
    hdrRow->addWidget(bellBtn);
    hdrRow->addWidget(delBtn);
    root->addLayout(hdrRow);

    // Multi-Account / Multi-Container Launch card (Sidekick style)
    auto* accFrame = new QFrame(this);
    accFrame->setStyleSheet(QStringLiteral("QFrame { background-color: %1; border: 1px solid %2; border-radius: 10px; }").arg(panelBg, borderCol));
    auto* accLay = new QVBoxLayout(accFrame);
    accLay->setContentsMargins(8, 8, 8, 8);
    accLay->setSpacing(4);

    auto* activeAccBtn = new QPushButton(
        QStringLiteral("●  %1 (%2)").arg(data.app.title, data.app.containerId),
        accFrame
    );
    activeAccBtn->setStyleSheet(QStringLiteral(
        "QPushButton { background-color: #1d4e89; color: white; border: none; border-radius: 8px; padding: 7px 10px; text-align: left; font-weight: 600; }"
    ));
    connect(activeAccBtn, &QPushButton::clicked, this, [this, app = data.app]() {
        accept();
        emit pinnedAppActivated(app);
    });
    accLay->addWidget(activeAccBtn);

    auto* addAccBtn = new QPushButton(I18n::tr("+  Megnyitás másik konténerrel (fiók)", "+  Open in another container (account)"), accFrame);
    addAccBtn->setObjectName(QStringLiteral("RowBtn"));
    connect(addAccBtn, &QPushButton::clicked, this, [this, addAccBtn, data]() {
        QMenu menu(this);
        for (const SidebarAppItem& c : data.containers) {
            if (!c.enabled) continue;
            QAction* act = menu.addAction(c.title);
            connect(act, &QAction::triggered, this, [this, app = data.app, cid = c.containerId]() {
                accept();
                emit openPinnedAppInContainerRequested(app, cid);
            });
        }
        menu.exec(addAccBtn->mapToGlobal(QPoint(0, addAccBtn->height())));
    });
    accLay->addWidget(addAccBtn);
    root->addWidget(accFrame);

    // RECENTLY USED section
    auto* recFrame = new QFrame(this);
    recFrame->setStyleSheet(QStringLiteral("QFrame { background-color: %1; border: 1px solid %2; border-radius: 10px; }").arg(panelBg, borderCol));
    auto* recLay = new QVBoxLayout(recFrame);
    recLay->setContentsMargins(8, 8, 8, 8);
    recLay->setSpacing(3);

    auto* recHdr = new QLabel(I18n::tr("LEGUTÓBB HASZNÁLT", "RECENTLY USED"), recFrame);
    recHdr->setStyleSheet(QStringLiteral("color: %1; font-size: 10px; font-weight: 700; border: none;").arg(mutedCol));
    recLay->addWidget(recHdr);

    if (data.recentUrls.isEmpty()) {
        auto* noneRec = new QLabel(I18n::tr("Nincs korábbi előzmény ennél az appnál.", "No recent URLs for this app."), recFrame);
        noneRec->setStyleSheet(QStringLiteral("color: %1; font-size: 11px; border: none;").arg(mutedCol));
        recLay->addWidget(noneRec);
    } else {
        for (const auto& pair : data.recentUrls) {
            const QString label = pair.first.isEmpty() ? pair.second.toString() : pair.first;
            auto* recBtn = new QPushButton(QStringLiteral("✦  %1").arg(label), recFrame);
            recBtn->setObjectName(QStringLiteral("RowBtn"));
            recBtn->setToolTip(pair.second.toString());
            connect(recBtn, &QPushButton::clicked, this, [this, url = pair.second, cid = data.app.containerId]() {
                accept();
                emit openRecentUrlRequested(url, cid);
            });
            recLay->addWidget(recBtn);
        }
    }
    root->addWidget(recFrame);

    // Footer: Running/Sleep/Close App (Sidekick style)
    auto* footRow = new QHBoxLayout();
    auto* stateLbl = new QLabel(
        data.isRunning ? I18n::tr("● Fut a memóriában", "● Running in memory")
                       : I18n::tr("○ Nincs betöltve", "○ Not loaded"),
        this
    );
    stateLbl->setStyleSheet(QStringLiteral("color: %1; font-size: 11px;").arg(mutedCol));
    footRow->addWidget(stateLbl, 1);

    auto* closeAppBtn = new QPushButton(
        data.isRunning ? I18n::tr("Close App (Altatás)", "Close App") : I18n::tr("Indítás", "Open App"),
        this
    );
    closeAppBtn->setObjectName(QStringLiteral("CloseAppBtn"));
    connect(closeAppBtn, &QPushButton::clicked, this, [this, data]() {
        accept();
        if (data.isRunning) {
            emit closePinnedAppTabsRequested(data.app);
        } else {
            emit pinnedAppActivated(data.app);
        }
    });
    footRow->addWidget(closeAppBtn);
    root->addLayout(footRow);

    positionAtAnchor(anchorRightTop);
    show();
}
