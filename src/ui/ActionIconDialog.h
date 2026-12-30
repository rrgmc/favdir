#pragma once

#include <QDialog>
#include <QString>

class ActionIconModel;
class QLabel;
class QLineEdit;
class QListView;
class QPushButton;

// Lists the bundled icons (IconLibrary) for the user to pick one for an action or a folder.
class ActionIconDialog : public QDialog
{
    Q_OBJECT

public:
    // `current` is the id of the icon there is, or empty.
    explicit ActionIconDialog(const QString &current, QWidget *parent = nullptr);

    // The id of the chosen icon; empty after "No icon".
    QString iconId() const { return m_iconId; }

private:
    void applyFilter();
    // Selects the icon with that id, or else the first one.
    void select(const QString &id);
    void updateSelection();

    QString m_iconId;
    ActionIconModel *m_model;
    QLineEdit *m_filter;
    QListView *m_list;
    QLabel *m_title;
    QPushButton *m_ok;
};
