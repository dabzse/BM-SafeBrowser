#include "CommandPaletteDialog.h"

#include "I18n.h"

#include <QApplication>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QStyledItemDelegate>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

constexpr int kActionIndexRole = Qt::UserRole + 1;
constexpr int kShortcutRole = Qt::UserRole + 2;
constexpr int kSubtitleRole = Qt::UserRole + 3;
constexpr int kIsHeaderRole = Qt::UserRole + 4;

class PaletteRowDelegate : public QStyledItemDelegate {
public:
    explicit PaletteRowDelegate(QObject* parent = nullptr)
        : QStyledItemDelegate(parent)
    {
    }

    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        Q_UNUSED(option);
        if (index.data(kIsHeaderRole).toBool()) {
            return QSize(0, 26);
        }
        const QString sub = index.data(kSubtitleRole).toString();
        return QSize(0, sub.isEmpty() ? 38 : 48);
    }

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);

        const bool light = qApp->palette().color(QPalette::Window).lightness() > 128;
        const bool isHeader = index.data(kIsHeaderRole).toBool();

        if (isHeader) {
            QFont f = option.font;
            f.setPointSize(10);
            f.setBold(true);
            painter->setFont(f);
            painter->setPen(light ? QColor(QStringLiteral("#64748b")) : QColor(QStringLiteral("#8b93a6")));
            const QRect textRect = option.rect.adjusted(14, 6, -14, 0);
            painter->drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter, index.data(Qt::DisplayRole).toString().toUpper());
            painter->restore();
            return;
        }

        const bool selected = option.state & QStyle::State_Selected;
        const bool hovered = option.state & QStyle::State_MouseOver;

        const QRect cardRect = option.rect.adjusted(6, 2, -6, -2);
        if (selected) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(light ? QColor(QStringLiteral("#2563eb")) : QColor(QStringLiteral("#1d5cb8")));
            painter->drawRoundedRect(cardRect, 8, 8);
        } else if (hovered) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(light ? QColor(QStringLiteral("#e2e8f0")) : QColor(QStringLiteral("#272b34")));
            painter->drawRoundedRect(cardRect, 8, 8);
        }

        // Right-aligned shortcut keycaps
        const QString shortcut = index.data(kShortcutRole).toString().trimmed();
        int rightPadding = 14;
        if (!shortcut.isEmpty()) {
            const QStringList keys = shortcut.split(QLatin1Char('+'), Qt::SkipEmptyParts);
            QFont keyFont = option.font;
            keyFont.setPointSize(10);
            keyFont.setWeight(QFont::Medium);
            painter->setFont(keyFont);
            const QFontMetrics kfm(keyFont);

            int xRight = cardRect.right() - 10;
            for (int k = keys.size() - 1; k >= 0; --k) {
                const QString part = keys.at(k).trimmed();
                const int w = kfm.horizontalAdvance(part) + 14;
                const int h = 22;
                const int y = cardRect.center().y() - h / 2;
                const QRect capRect(xRight - w, y, w, h);

                painter->setPen(selected
                    ? QColor(255, 255, 255, 90)
                    : (light ? QColor(QStringLiteral("#cbd5e1")) : QColor(QStringLiteral("#464d5d"))));
                painter->setBrush(selected
                    ? QColor(255, 255, 255, 36)
                    : (light ? QColor(QStringLiteral("#f1f5f9")) : QColor(QStringLiteral("#2c313c"))));
                painter->drawRoundedRect(capRect, 5, 5);

                painter->setPen(selected
                    ? Qt::white
                    : (light ? QColor(QStringLiteral("#334155")) : QColor(QStringLiteral("#d6dae2"))));
                painter->drawText(capRect, Qt::AlignCenter, part);
                xRight = capRect.left() - 5;
            }
            rightPadding = (cardRect.right() - xRight) + 12;
        }

        const QString title = index.data(Qt::DisplayRole).toString();
        const QString sub = index.data(kSubtitleRole).toString();

        QFont titleFont = option.font;
        titleFont.setPointSize(12);
        painter->setFont(titleFont);
        painter->setPen(selected
            ? Qt::white
            : (light ? QColor(QStringLiteral("#0f172a")) : QColor(QStringLiteral("#eceff4"))));

        if (sub.isEmpty()) {
            const QRect titleRect = cardRect.adjusted(12, 0, -rightPadding, 0);
            const QString elided = painter->fontMetrics().elidedText(title, Qt::ElideRight, titleRect.width());
            painter->drawText(titleRect, Qt::AlignLeft | Qt::AlignVCenter, elided);
        } else {
            const QRect titleRect = cardRect.adjusted(12, 4, -rightPadding, -18);
            const QString elidedTitle = painter->fontMetrics().elidedText(title, Qt::ElideRight, titleRect.width());
            painter->drawText(titleRect, Qt::AlignLeft | Qt::AlignVCenter, elidedTitle);

            QFont subFont = option.font;
            subFont.setPointSize(10);
            painter->setFont(subFont);
            painter->setPen(selected
                ? QColor(255, 255, 255, 210)
                : (light ? QColor(QStringLiteral("#64748b")) : QColor(QStringLiteral("#94a3b8"))));
            const QRect subRect = cardRect.adjusted(12, 24, -rightPadding, -4);
            const QString elidedSub = painter->fontMetrics().elidedText(sub, Qt::ElideMiddle, subRect.width());
            painter->drawText(subRect, Qt::AlignLeft | Qt::AlignVCenter, elidedSub);
        }

        painter->restore();
    }
};

} // namespace

CommandPaletteDialog::CommandPaletteDialog(const QList<PaletteAction>& actions,
                                           const QString& initialQuery,
                                           QWidget* parent)
    : QDialog(parent)
    , m_actions(actions)
{
    setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
    setModal(true);
    setWindowTitle(I18n::tr("Globális kereső (Ctrl+K)", "Global Search (Ctrl+K)"));
    resize(680, 500);

    const bool light = qApp->palette().color(QPalette::Window).lightness() > 128;
    const QString bgCol = light ? QStringLiteral("#ffffff") : QStringLiteral("#1d1f24");
    const QString borderCol = light ? QStringLiteral("#cbd5e1") : QColor(QStringLiteral("#343946")).name();
    const QString inputBg = light ? QStringLiteral("#f1f5f9") : QStringLiteral("#14161a");
    const QString textCol = light ? QStringLiteral("#0f172a") : QStringLiteral("#f1f5f9");
    const QString mutedCol = light ? QStringLiteral("#64748b") : QStringLiteral("#8b93a6");

    setStyleSheet(QStringLiteral(
        "QDialog { background-color: %1; border: 1px solid %2; border-radius: 12px; }"
    ).arg(bgCol, borderCol));

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(12, 12, 12, 8);
    root->setSpacing(8);

    // Search bar row
    auto* searchFrame = new QFrame(this);
    searchFrame->setStyleSheet(QStringLiteral(
        "QFrame { background-color: %1; border: 1px solid %2; border-radius: 10px; }"
    ).arg(inputBg, borderCol));
    auto* searchLayout = new QHBoxLayout(searchFrame);
    searchLayout->setContentsMargins(12, 6, 10, 6);
    searchLayout->setSpacing(8);

    auto* iconLbl = new QLabel(QStringLiteral("🔍"), searchFrame);
    iconLbl->setStyleSheet(QStringLiteral("border: none; background: transparent; font-size: 15px;"));
    m_filterEdit = new QLineEdit(searchFrame);
    m_filterEdit->setStyleSheet(QStringLiteral(
        "QLineEdit { border: none; background: transparent; color: %1; font-size: 14px; }"
    ).arg(textCol));
    m_filterEdit->setPlaceholderText(I18n::tr(
        "Keresés appokban, fülekben, könyvjelzőkben, előzményekben és parancsokban...",
        "Search apps, tabs, bookmarks, history and commands..."
    ));
    m_filterEdit->installEventFilter(this);

    auto* closeBtn = new QToolButton(searchFrame);
    closeBtn->setText(QStringLiteral("✕"));
    closeBtn->setToolTip(QStringLiteral("Esc"));
    closeBtn->setStyleSheet(QStringLiteral("border: none; background: transparent; color: %1;").arg(mutedCol));
    connect(closeBtn, &QToolButton::clicked, this, &QDialog::reject);

    searchLayout->addWidget(iconLbl);
    searchLayout->addWidget(m_filterEdit, 1);
    searchLayout->addWidget(closeBtn);
    root->addWidget(searchFrame);

    // Quick banner hint (Sidekick style)
    auto* hintBanner = new QFrame(this);
    hintBanner->setStyleSheet(QStringLiteral(
        "QFrame { background-color: %1; border-radius: 8px; }"
    ).arg(light ? QStringLiteral("#fef3c7") : QStringLiteral("#3f3a1c")));
    auto* bannerLayout = new QHBoxLayout(hintBanner);
    bannerLayout->setContentsMargins(12, 8, 10, 8);
    auto* bannerLbl = new QLabel(
        I18n::tr("🔍 <b>Globális kereső</b> — Fülek, appok, előzmények, könyvjelzők és gyorsbillentyűk egy helyen.",
                 "🔍 <b>Global Search</b> — Search tabs, apps, history, bookmarks and shortcuts in one place."),
        hintBanner
    );
    bannerLbl->setStyleSheet(QStringLiteral("background: transparent; color: %1; font-size: 12px;")
        .arg(light ? QStringLiteral("#78350f") : QStringLiteral("#f5edd2")));
    bannerLbl->setWordWrap(true);
    auto* dismissBannerBtn = new QToolButton(hintBanner);
    dismissBannerBtn->setText(QStringLiteral("✕"));
    dismissBannerBtn->setStyleSheet(QStringLiteral("border: none; background: transparent; color: %1;").arg(mutedCol));
    connect(dismissBannerBtn, &QToolButton::clicked, hintBanner, &QWidget::hide);
    bannerLayout->addWidget(bannerLbl, 1);
    bannerLayout->addWidget(dismissBannerBtn);
    root->addWidget(hintBanner);

    // Results list
    m_list = new QListWidget(this);
    m_list->setItemDelegate(new PaletteRowDelegate(m_list));
    m_list->setMouseTracking(true);
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list->setStyleSheet(QStringLiteral(
        "QListWidget { border: none; background: transparent; outline: none; }"
    ));
    connect(m_list, &QListWidget::itemActivated, this, [this](QListWidgetItem*) {
        onItemActivated();
    });
    connect(m_list, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) {
        if (item && !item->data(kIsHeaderRole).toBool()) {
            onItemActivated();
        }
    });
    root->addWidget(m_list, 1);

    // Footer bar (Sidekick style)
    auto* footerLbl = new QLabel(
        I18n::tr("↑↓ Navigálás   •   Enter Megnyitás / Végrehajtás   •   Esc Bezárás",
                 "↑↓ Navigate   •   Enter Open / Run   •   Esc Close"),
        this
    );
    footerLbl->setStyleSheet(QStringLiteral("color: %1; font-size: 11px; padding: 2px 6px;").arg(mutedCol));
    root->addWidget(footerLbl);

    connect(m_filterEdit, &QLineEdit::textChanged, this, &CommandPaletteDialog::onFilterChanged);
    connect(m_filterEdit, &QLineEdit::returnPressed, this, &CommandPaletteDialog::onItemActivated);

    if (!initialQuery.isEmpty()) {
        m_filterEdit->setText(initialQuery);
    } else {
        onFilterChanged(QString());
    }
    m_filterEdit->setFocus();

    if (parent) {
        const QPoint center = parent->geometry().center();
        move(center.x() - width() / 2, parent->geometry().top() + 72);
    }
}

bool CommandPaletteDialog::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_filterEdit && event->type() == QEvent::KeyPress) {
        auto* ke = static_cast<QKeyEvent*>(event);
        if (ke->key() == Qt::Key_Down) {
            moveSelection(1);
            return true;
        }
        if (ke->key() == Qt::Key_Up) {
            moveSelection(-1);
            return true;
        }
        if (ke->key() == Qt::Key_Escape) {
            reject();
            return true;
        }
    }
    return QDialog::eventFilter(watched, event);
}

void CommandPaletteDialog::moveSelection(int delta)
{
    const int count = m_list->count();
    if (count == 0) {
        return;
    }
    int row = m_list->currentRow();
    for (int step = 0; step < count; ++step) {
        row = (row + delta + count) % count;
        if (auto* item = m_list->item(row); item && !item->data(kIsHeaderRole).toBool()) {
            m_list->setCurrentRow(row);
            m_list->scrollToItem(item);
            return;
        }
    }
}

void CommandPaletteDialog::onFilterChanged(const QString& text)
{
    m_list->clear();
    m_rowToActionIndex.clear();

    const QString query = text.trimmed().toLower();
    QString currentCategory;
    int firstSelectableRow = -1;

    for (int i = 0; i < m_actions.size(); ++i) {
        const PaletteAction& act = m_actions.at(i);
        const QString searchable = QStringLiteral("%1 %2 %3 %4")
            .arg(act.category, act.label, act.subtitle, act.shortcut)
            .toLower();
        if (!query.isEmpty() && !searchable.contains(query)) {
            continue;
        }

        if (act.category != currentCategory) {
            currentCategory = act.category;
            auto* hdr = new QListWidgetItem(currentCategory);
            hdr->setFlags(Qt::NoItemFlags);
            hdr->setData(kIsHeaderRole, true);
            m_list->addItem(hdr);
            m_rowToActionIndex.append(-1);
        }

        auto* item = new QListWidgetItem(act.label);
        item->setData(kIsHeaderRole, false);
        item->setData(kActionIndexRole, i);
        item->setData(kShortcutRole, act.shortcut);
        item->setData(kSubtitleRole, act.subtitle);
        m_list->addItem(item);
        m_rowToActionIndex.append(i);

        if (firstSelectableRow < 0) {
            firstSelectableRow = m_list->count() - 1;
        }
    }

    if (firstSelectableRow >= 0) {
        m_list->setCurrentRow(firstSelectableRow);
    }
}

void CommandPaletteDialog::onItemActivated()
{
    const int row = m_list->currentRow();
    if (row < 0 || row >= m_rowToActionIndex.size()) {
        return;
    }
    const int actionIdx = m_rowToActionIndex.at(row);
    if (actionIdx < 0 || actionIdx >= m_actions.size()) {
        return;
    }
    accept();
    if (m_actions.at(actionIdx).callback) {
        m_actions.at(actionIdx).callback();
    }
}
