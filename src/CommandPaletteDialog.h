#pragma once

#include <QDialog>
#include <QList>
#include <QString>
#include <functional>

class QEvent;
class QLineEdit;
class QListWidget;

struct PaletteAction {
    QString label;
    QString category;
    QString shortcut;
    QString subtitle;
    std::function<void()> callback;
};

/**
 * @brief Sidekick-inspired frameless Global Search / Command Palette (Ctrl+K / Alt+S)
 *        with grouped sections, right-aligned shortcut keycaps, and instant keyboard navigation.
 */
class CommandPaletteDialog : public QDialog {
    Q_OBJECT

public:
    explicit CommandPaletteDialog(const QList<PaletteAction>& actions,
                                  const QString& initialQuery = QString(),
                                  QWidget* parent = nullptr);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private slots:
    void onFilterChanged(const QString& text);
    void onItemActivated();

private:
    void moveSelection(int delta);

    QLineEdit* m_filterEdit = nullptr;
    QListWidget* m_list = nullptr;
    QList<PaletteAction> m_actions;
    QList<int> m_rowToActionIndex;
};
