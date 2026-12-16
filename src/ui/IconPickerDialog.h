#pragma once

#include <QDialog>
#include <QStringList>

class QListWidget;

// Lists the icons IconFinder found in a folder, best first, for the user to pick one.
class IconPickerDialog : public QDialog
{
    Q_OBJECT

public:
    // `paths` are absolute; `current` is selected when it is one of them, else the first is.
    IconPickerDialog(const QString &folder, const QStringList &paths, const QString &current,
                     QWidget *parent = nullptr);

    // The chosen icon's absolute path.
    QString path() const;

private:
    QListWidget *m_list;
};
