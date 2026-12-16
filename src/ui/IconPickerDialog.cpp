#include "IconPickerDialog.h"

#include "FolderIcon.h"

#include <QDialogButtonBox>
#include <QDir>
#include <QLabel>
#include <QListWidget>
#include <QVBoxLayout>

namespace {
constexpr int PreviewSize = 40;
}

IconPickerDialog::IconPickerDialog(const QString &folder, const QStringList &paths,
                                   const QString &current, QWidget *parent)
    : QDialog(parent)
    , m_list(new QListWidget(this))
{
    setWindowTitle(tr("Choose icon"));
    const qreal dpr = devicePixelRatioF();
    m_list->setIconSize(QSize(PreviewSize, PreviewSize));
    m_list->setUniformItemSizes(true);
    const QDir dir(folder);
    for (const QString &path : paths) {
        auto *item = new QListWidgetItem(QIcon(FolderIcon::pixmap(path, PreviewSize, dpr)),
                                         QDir::toNativeSeparators(dir.relativeFilePath(path)),
                                         m_list);
        item->setData(Qt::UserRole, path);
        item->setToolTip(QDir::toNativeSeparators(path));
    }
    const int selected = paths.indexOf(current);
    m_list->setCurrentRow(selected >= 0 ? selected : 0);
    connect(m_list, &QListWidget::itemDoubleClicked, this, &QDialog::accept);

    auto *label = new QLabel(tr("Images in this folder that look like its icon, the likeliest first:"),
                             this);
    label->setWordWrap(true);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(label);
    layout->addWidget(m_list, 1);
    layout->addWidget(buttons);
    resize(520, 420);
}

QString IconPickerDialog::path() const
{
    const QListWidgetItem *item = m_list->currentItem();
    return item ? item->data(Qt::UserRole).toString() : QString();
}
