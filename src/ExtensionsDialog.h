#pragma once

#include <QDialog>

class QListWidget;

/**
 * @brief Lists portable extensions & plugins (.js UserScripts, .crx, .xpi)
 *        located in extensions/ and plugins/ beside the executable.
 */
class ExtensionsDialog : public QDialog {
    Q_OBJECT

public:
    explicit ExtensionsDialog(QWidget* parent = nullptr);

private slots:
    void refreshList();
    void openExtensionsFolder();

private:
    QListWidget* m_list = nullptr;
};
