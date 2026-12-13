#pragma once

#include <QList>
#include <QString>
#include <QUrl>
#include <QWidget>

class QEnterEvent;
class QEvent;
class QToolButton;
class QVBoxLayout;

struct QuickAppItem {
    QString id;
    QString title;
    QUrl url;
    QString icon;
};

/**
 * @brief Narrow Brave/Edge-inspired right quick-access dock.
 *        Supports 3 display modes: "always", "never", and "hover" (edge auto-expand).
 */
class RightQuickDock : public QWidget {
    Q_OBJECT

public:
    explicit RightQuickDock(QWidget* parent = nullptr);

    void setDisplayMode(const QString& mode);
    QString displayMode() const { return m_displayMode; }

    void setQuickApps(const QList<QuickAppItem>& apps);
    void addQuickApp(const QuickAppItem& app);
    const QList<QuickAppItem>& quickApps() const { return m_apps; }

signals:
    void quickAppActivated(const QuickAppItem& app);
    void addQuickAppRequested();
    void quickAppRemoved(const QString& id);

protected:
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    void rebuildButtons();
    void applyCollapsedState(bool collapsed);

    QVBoxLayout* m_appsLayout = nullptr;
    QToolButton* m_addBtn = nullptr;
    QList<QuickAppItem> m_apps;
    QList<QToolButton*> m_buttons;
    QString m_displayMode = QStringLiteral("always");
};
