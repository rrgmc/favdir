#include "MissingIconsDialog.h"

#include "FolderIcon.h"
#include "IconPickerDialog.h"
#include "ItemCheckStyle.h"
#include "model/IconLibrary.h"

#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {
constexpr int PreviewSize = 32;
constexpr int IdRole = Qt::UserRole + 1;
constexpr int PathRole = Qt::UserRole + 2;
constexpr int CandidatesRole = Qt::UserRole + 3;
constexpr int ChosenRole = Qt::UserRole + 4;
} // namespace

bool MissingIconsDialog::lacksImage(const Folder &folder)
{
    return folder.icon.isEmpty() || IconLibrary::isId(folder.icon);
}

QList<Folder> MissingIconsDialog::foldersToScan(const QList<Folder> &folders)
{
    QList<Folder> result;
    for (const Folder &f : folders)
        if (lacksImage(f) && !f.path.isEmpty() && QFileInfo(f.path).isDir())
            result.append(f);
    return result;
}

MissingIconsDialog::MissingIconsDialog(const QList<Suggestion> &suggestions, int unmatched,
                                       QWidget *parent)
    : QDialog(parent)
    , m_list(new QTreeWidget(this))
    , m_chooseOther(new QPushButton(tr("&Choose another…"), this))
{
    setWindowTitle(tr("Find missing icons"));

    m_list->setColumnCount(2);
    m_list->setHeaderLabels({tr("Folder"), tr("Icon")});
    m_list->setRootIsDecorated(false);
    m_list->setUniformRowHeights(true);
    m_list->setIconSize(QSize(PreviewSize, PreviewSize));
    m_list->header()->setStretchLastSection(true);
    bool anyBundled = false;
    for (const Suggestion &s : suggestions) {
        if (s.candidates.isEmpty())
            continue;
        auto *item = new QTreeWidgetItem(m_list);
        item->setText(0, s.name);
        item->setToolTip(0, QDir::toNativeSeparators(s.path));
        item->setData(0, IdRole, s.id);
        item->setData(0, PathRole, s.path);
        item->setData(0, CandidatesRole, s.candidates);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        setChoice(item, s.candidates.first());
        if (s.hasBundledIcon) {
            item->setCheckState(0, Qt::Unchecked);
            anyBundled = true;
        }
    }
    m_list->resizeColumnToContents(0);
    if (m_list->topLevelItemCount() > 0)
        m_list->setCurrentItem(m_list->topLevelItem(0));
    ItemCheckStyle::apply(m_list);
    connect(m_list, &QTreeWidget::itemDoubleClicked, this,
            [this](QTreeWidgetItem *item) { chooseOther(item); });
    connect(m_list, &QTreeWidget::itemChanged, this, &MissingIconsDialog::updateButtons);
    connect(m_list, &QTreeWidget::currentItemChanged, this, &MissingIconsDialog::updateButtons);

    m_chooseOther->setToolTip(tr("Lists the other images in the folder that look like its icon"));
    connect(m_chooseOther, &QPushButton::clicked, this,
            [this] { chooseOther(m_list->currentItem()); });
    auto *row = new QHBoxLayout;
    row->addWidget(m_chooseOther);
    row->addStretch(1);

    QString text = tr("favdir found these icons. Check the ones you want, or choose another of the "
                      "images found in a folder.");
    if (anyBundled)
        text += QLatin1Char(' ')
                + tr("Folders that show a bundled icon start unchecked and keep it unless you check "
                     "them.");
    if (unmatched > 0)
        text += QLatin1Char(' ')
                + (unmatched == 1
                       ? tr("One other folder had no image that looks like an icon.")
                       : tr("%1 other folders had no image that looks like an icon.")
                             .arg(unmatched));
    auto *label = new QLabel(text, this);
    label->setWordWrap(true);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_ok = buttons->button(QDialogButtonBox::Ok);
    m_ok->setText(tr("&Set icons"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(label);
    layout->addWidget(m_list, 1);
    layout->addLayout(row);
    layout->addWidget(buttons);
    resize(620, 520);
    updateButtons();
}

void MissingIconsDialog::setChoice(QTreeWidgetItem *item, const QString &path)
{
    if (!item || path.isEmpty())
        return;
    const QDir dir(item->data(0, PathRole).toString());
    item->setData(0, ChosenRole, path);
    item->setIcon(0, QIcon(FolderIcon::pixmap(path, PreviewSize, devicePixelRatioF())));
    item->setText(1, QDir::toNativeSeparators(dir.relativeFilePath(path)));
    item->setToolTip(1, QDir::toNativeSeparators(path));
    item->setCheckState(0, Qt::Checked);
}

void MissingIconsDialog::chooseOther(QTreeWidgetItem *item)
{
    if (!item)
        return;
    IconPickerDialog picker(item->data(0, PathRole).toString(),
                            item->data(0, CandidatesRole).toStringList(),
                            item->data(0, ChosenRole).toString(), this);
    picker.setWindowTitle(tr("Choose icon for %1").arg(item->text(0)));
    if (picker.exec() == QDialog::Accepted)
        setChoice(item, picker.path());
}

void MissingIconsDialog::updateButtons()
{
    m_chooseOther->setEnabled(m_list->currentItem() != nullptr);
    if (m_ok)
        m_ok->setEnabled(!chosen().isEmpty());
}

QList<std::pair<QUuid, QString>> MissingIconsDialog::chosen() const
{
    QList<std::pair<QUuid, QString>> result;
    for (int i = 0; i < m_list->topLevelItemCount(); ++i) {
        const QTreeWidgetItem *item = m_list->topLevelItem(i);
        if (item->checkState(0) == Qt::Checked)
            result.append({item->data(0, IdRole).toUuid(), item->data(0, ChosenRole).toString()});
    }
    return result;
}
