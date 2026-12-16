#pragma once

#include "model/Folder.h"

#include <QDialog>
#include <QList>
#include <QStringList>
#include <QUuid>

#include <utility>

class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

// Shows the icon IconFinder suggests for each folder that has none, every one checked. The user
// unchecks the ones they do not want, or picks another of the images found for a folder.
class MissingIconsDialog : public QDialog
{
    Q_OBJECT

public:
    struct Suggestion
    {
        QUuid id;
        QString name;
        QString path;
        QStringList candidates;  // absolute, best first; the first is suggested
    };

    // The folders a scan looks at: no icon, and a path that is an existing folder.
    static QList<Folder> foldersWithoutIcon(const QList<Folder> &folders);

    // `unmatched` counts the folders without an icon in which IconFinder found nothing.
    MissingIconsDialog(const QList<Suggestion> &suggestions, int unmatched,
                       QWidget *parent = nullptr);

    // The chosen icon's absolute path for each checked folder, in list order.
    QList<std::pair<QUuid, QString>> chosen() const;

    QTreeWidget *list() const { return m_list; }

    // Picks another of the folder's candidates for the item; checks it.
    void setChoice(QTreeWidgetItem *item, const QString &path);

private:
    void chooseOther(QTreeWidgetItem *item);
    void updateButtons();

    QTreeWidget *m_list;
    QPushButton *m_chooseOther;
    QPushButton *m_ok = nullptr;
};
