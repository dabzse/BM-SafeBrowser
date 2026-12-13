#include "PasswordManagerDialog.h"

#include "PortablePaths.h"

#include <QCheckBox>
#include <QClipboard>
#include <QDialogButtonBox>
#include <QFile>
#include <QFormLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

PasswordManagerDialog::PasswordManagerDialog(QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("Jelszókezelő (Portable)"));
    resize(640, 420);

    auto* root = new QVBoxLayout(this);

    auto* infoLabel = new QLabel(
        QStringLiteral("Tárolási hely: %1").arg(PortablePaths::passwordsFilePath()),
        this
    );
    infoLabel->setStyleSheet(QStringLiteral("color: #8fa1b3; font-size: 13px;"));
    root->addWidget(infoLabel);

    m_table = new QTableWidget(0, 3, this);
    m_table->setHorizontalHeaderLabels({QStringLiteral("Weboldal"), QStringLiteral("Felhasználónév"), QStringLiteral("Jelszó")});
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    root->addWidget(m_table, 1);

    auto* controls = new QHBoxLayout();
    auto* addBtn = new QPushButton(QStringLiteral("+ Új jelszó"), this);
    auto* copyBtn = new QPushButton(QStringLiteral("Jelszó másolása"), this);
    auto* delBtn = new QPushButton(QStringLiteral("Törlés"), this);
    auto* showCheck = new QCheckBox(QStringLiteral("Jelszavak megjelenítése"), this);

    connect(addBtn, &QPushButton::clicked, this, &PasswordManagerDialog::onAddEntry);
    connect(copyBtn, &QPushButton::clicked, this, &PasswordManagerDialog::onCopyPassword);
    connect(delBtn, &QPushButton::clicked, this, &PasswordManagerDialog::onDeleteEntry);
    connect(showCheck, &QCheckBox::toggled, this, &PasswordManagerDialog::onToggleShowPasswords);

    controls->addWidget(addBtn);
    controls->addWidget(copyBtn);
    controls->addWidget(delBtn);
    controls->addStretch(1);
    controls->addWidget(showCheck);
    root->addLayout(controls);

    auto* closeBox = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(closeBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(closeBox);

    loadEntries();
    refreshTable();
}

void PasswordManagerDialog::onAddEntry()
{
    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("Új hitelesítő adat"));

    auto* form = new QFormLayout(&dlg);
    auto* siteEdit = new QLineEdit(&dlg);
    siteEdit->setPlaceholderText(QStringLiteral("pl. github.com"));
    auto* userEdit = new QLineEdit(&dlg);
    auto* passEdit = new QLineEdit(&dlg);
    passEdit->setEchoMode(QLineEdit::Password);

    form->addRow(QStringLiteral("Weboldal:"), siteEdit);
    form->addRow(QStringLiteral("Felhasználónév:"), userEdit);
    form->addRow(QStringLiteral("Jelszó:"), passEdit);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    form->addRow(buttons);

    if (dlg.exec() != QDialog::Accepted) {
        return;
    }

    if (siteEdit->text().trimmed().isEmpty() || passEdit->text().isEmpty()) {
        return;
    }

    m_entries.append({siteEdit->text().trimmed(), userEdit->text().trimmed(), passEdit->text()});
    saveEntries();
    refreshTable();
}

void PasswordManagerDialog::onCopyPassword()
{
    const int row = m_table->currentRow();
    if (row < 0 || row >= m_entries.size()) {
        return;
    }
    if (auto* clipboard = QGuiApplication::clipboard()) {
        clipboard->setText(m_entries.at(row).password);
    }
}

void PasswordManagerDialog::onDeleteEntry()
{
    const int row = m_table->currentRow();
    if (row < 0 || row >= m_entries.size()) {
        return;
    }
    m_entries.removeAt(row);
    saveEntries();
    refreshTable();
}

void PasswordManagerDialog::onToggleShowPasswords(bool show)
{
    m_showPasswords = show;
    refreshTable();
}

void PasswordManagerDialog::loadEntries()
{
    m_entries.clear();
    QFile file(PortablePaths::passwordsFilePath());
    if (!file.exists() || !file.open(QIODevice::ReadOnly)) {
        return;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isArray()) {
        return;
    }
    for (const QJsonValue& val : doc.array()) {
        const QJsonObject obj = val.toObject();
        PasswordEntry entry;
        entry.site = obj.value(QStringLiteral("site")).toString();
        entry.username = obj.value(QStringLiteral("username")).toString();
        entry.password = obj.value(QStringLiteral("password")).toString();
        if (!entry.site.isEmpty()) {
            m_entries.append(entry);
        }
    }
}

void PasswordManagerDialog::saveEntries() const
{
    PortablePaths::ensureDirectories();
    QJsonArray arr;
    for (const PasswordEntry& entry : m_entries) {
        QJsonObject obj;
        obj.insert(QStringLiteral("site"), entry.site);
        obj.insert(QStringLiteral("username"), entry.username);
        obj.insert(QStringLiteral("password"), entry.password);
        arr.append(obj);
    }
    QFile file(PortablePaths::passwordsFilePath());
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        file.write(QJsonDocument(arr).toJson(QJsonDocument::Indented));
    }
}

void PasswordManagerDialog::refreshTable()
{
    m_table->setRowCount(m_entries.size());
    for (int i = 0; i < m_entries.size(); ++i) {
        const PasswordEntry& entry = m_entries.at(i);
        m_table->setItem(i, 0, new QTableWidgetItem(entry.site));
        m_table->setItem(i, 1, new QTableWidgetItem(entry.username));
        m_table->setItem(i, 2, new QTableWidgetItem(m_showPasswords ? entry.password : QStringLiteral("••••••••")));
    }
}
