#pragma once

#include <QDialog>
#include <QIcon>
#include <QList>
#include <QString>

class QEvent;
class QLineEdit;
class QPushButton;
class QToolButton;
class QVBoxLayout;
class QWidget;

struct TabHubOpenEntry {
    int globalIndex = -1;
    QString title;
    QString urlString;
    QString host;
    QString containerId;
    QString ageText;
    QIcon icon;
    bool isActive = false;
    bool isPinned = false;
    bool isMuted = false;
    bool isSleeping = false;
};

struct TabHubClosedEntry {
    int closedIndex = -1;
    QString title;
    QString urlString;
    QString containerId;
};

/**
 * @brief Edge Tab Actions + Brave Tab Search Hub (Ctrl+Shift+A / tab-strip dropdown):
 *        - Toggle Vertical Tabs
 *        - Organize Tabs (close duplicates, sort by domain, sleep inactive)
 *        - Live tab search
 *        - Collapsible "Open Tabs" (2-line Brave rows with favicon, domain + relative time, inline close)
 *        - Collapsible "Recently Closed" tabs list
 */
class TabSearchPopup : public QDialog {
    Q_OBJECT

public:
    explicit TabSearchPopup(const QList<TabHubOpenEntry>& openTabs,
                            const QList<TabHubClosedEntry>& closedTabs,
                            bool verticalTabsActive,
                            QWidget* parent = nullptr);

    void setAnchorPoint(const QPoint& globalBottomLeft);

signals:
    void focusTabRequested(int globalIndex);
    void closeTabRequested(int globalIndex);
    void reopenClosedRequested(int closedIndex);
    void toggleVerticalTabsRequested();
    void closeDuplicateTabsRequested();
    void sortTabsByDomainRequested();
    void sleepInactiveNowRequested();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void rebuildLists();
    void updateSectionVisibility();

    QList<TabHubOpenEntry> m_openTabs;
    QList<TabHubClosedEntry> m_closedTabs;
    bool m_verticalTabsActive = false;
    bool m_openExpanded = true;
    bool m_closedExpanded = true;

    QLineEdit* m_searchEdit = nullptr;
    QPushButton* m_openHeaderBtn = nullptr;
    QWidget* m_openListContainer = nullptr;
    QVBoxLayout* m_openListLayout = nullptr;
    QPushButton* m_closedHeaderBtn = nullptr;
    QWidget* m_closedListContainer = nullptr;
    QVBoxLayout* m_closedListLayout = nullptr;
    QWidget* m_organizeRow = nullptr;
};
