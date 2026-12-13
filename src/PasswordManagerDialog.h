#pragma once

#include <QDialog>
#include <QList>
#include <QString>

class QTableWidget;

struct PasswordEntry {
    QString site;
    QString username;
    QString password;
};

/**
 * @brief Portable password manager dialog storing credentials in data/passwords.json.
 */
class PasswordManagerDialog : public QDialog {
    Q_OBJECT

public:
    explicit PasswordManagerDialog(QWidget* parent = nullptr);

private slots:
    void onAddEntry();
    void onCopyPassword();
    void onDeleteEntry();
    void onToggleShowPasswords(bool show);

private:
    void loadEntries();
    void saveEntries() const;
    void refreshTable();

    QTableWidget* m_table = nullptr;
    QList<PasswordEntry> m_entries;
    bool m_showPasswords = false;
};
