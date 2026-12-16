#pragma once

#include "model/Folder.h"

#include <QDialog>

class ActionTableEditor;
class FolderStore;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;

// Edits a folder: name, path, icon, placeholder colour, which global actions it shows, and its
// own actions.
class FolderDialog : public QDialog
{
    Q_OBJECT

public:
    FolderDialog(const FolderStore *store, const Folder &folder, QWidget *parent = nullptr);

    Folder folder() const;

    void accept() override;

    // The icon's absolute path, or empty. Folder::icon holds it relative to the folder when the
    // file is inside it.
    QString iconPath() const { return m_iconPath; }
    void setIconPath(const QString &path);

    // The colour of the placeholder box; invalid means automatic.
    QColor placeholderColor() const { return m_placeholderColor; }
    void setPlaceholderColor(const QColor &color);

private:
    QString folderPath() const;
    void updatePreview();
    void chooseIcon();
    void findIcon();

    const FolderStore *m_store;
    Folder m_folder;
    QLineEdit *m_name;
    QLineEdit *m_path;
    QString m_iconPath;
    QLabel *m_iconPreview;
    QLabel *m_iconName;
    QPushButton *m_removeIcon;
    QColor m_placeholderColor;
    QPushButton *m_placeholderButton;
    QPushButton *m_placeholderReset;
    QListWidget *m_globalActions;
    ActionTableEditor *m_customActions;
};
