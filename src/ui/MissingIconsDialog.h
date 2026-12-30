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

// Shows the icon IconFinder suggests for each folder without an image of its own. Folders with no
// icon start checked; those that show a bundled icon start unchecked, so that an icon the user chose
// is replaced only when they ask. The user can also pick another of the images found for a folder.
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
        bool hasBundledIcon = false;
    };

    // Whether the folder has no image as its icon: it has no icon, or a bundled one.
    static bool lacksImage(const Folder &folder);

    // The folders a scan looks at: those that lack an image and whose path is an existing folder.
    static QList<Folder> foldersToScan(const QList<Folder> &folders);

    // `unmatched` counts the scanned folders in which IconFinder found nothing.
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
