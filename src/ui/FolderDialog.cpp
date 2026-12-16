#include "FolderDialog.h"

#include "ActionTableEditor.h"
#include "FolderIcon.h"
#include "ItemCheckStyle.h"
#include "model/FolderStore.h"
#include "model/IconFinder.h"

#include <QApplication>
#include <QColorDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>

#include <algorithm>

namespace {
constexpr int IdRole = Qt::UserRole + 1;
constexpr int PreviewSize = 40;

// Lists the icons IconFinder found in a folder, best first, for the user to pick one.
class IconPickerDialog : public QDialog
{
public:
    IconPickerDialog(const QString &folder, const QStringList &paths, QWidget *parent)
        : QDialog(parent)
        , m_list(new QListWidget(this))
    {
        setWindowTitle(FolderDialog::tr("Choose icon"));
        const qreal dpr = devicePixelRatioF();
        m_list->setIconSize(QSize(PreviewSize, PreviewSize));
        m_list->setUniformItemSizes(true);
        const QDir dir(folder);
        for (const QString &path : paths) {
            auto *item = new QListWidgetItem(
                QIcon(FolderIcon::pixmap(path, PreviewSize, dpr)),
                QDir::toNativeSeparators(dir.relativeFilePath(path)), m_list);
            item->setData(Qt::UserRole, path);
            item->setToolTip(QDir::toNativeSeparators(path));
        }
        m_list->setCurrentRow(0);
        connect(m_list, &QListWidget::itemDoubleClicked, this, &QDialog::accept);

        auto *label = new QLabel(
            FolderDialog::tr("Images in this folder that look like its icon, the likeliest first:"),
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

    QString path() const
    {
        const QListWidgetItem *item = m_list->currentItem();
        return item ? item->data(Qt::UserRole).toString() : QString();
    }

private:
    QListWidget *m_list;
};
} // namespace

FolderDialog::FolderDialog(const FolderStore *store, const Folder &folder, QWidget *parent)
    : QDialog(parent)
    , m_store(store)
    , m_folder(folder)
    , m_name(new QLineEdit(folder.name, this))
    , m_path(new QLineEdit(QDir::toNativeSeparators(folder.path), this))
    , m_iconPreview(new QLabel(this))
    , m_iconName(new QLabel(this))
    , m_removeIcon(new QPushButton(tr("Re&move"), this))
    , m_placeholderButton(new QPushButton(this))
    , m_placeholderReset(new QPushButton(tr("Use au&tomatic"), this))
    , m_globalActions(new QListWidget(this))
    , m_customActions(new ActionTableEditor(ActionTableEditor::Mode::Folder, this))
{
    setWindowTitle(tr("Edit folder"));

    auto *browse = new QPushButton(tr("&Browse…"), this);
    connect(browse, &QPushButton::clicked, this, [this] {
        const QString dir = QFileDialog::getExistingDirectory(this, tr("Choose folder"),
                                                              m_path->text());
        if (dir.isEmpty())
            return;
        m_path->setText(QDir::toNativeSeparators(dir));
        if (m_name->text().trimmed().isEmpty())
            m_name->setText(QFileInfo(dir).fileName());
    });
    auto *pathRow = new QHBoxLayout;
    pathRow->addWidget(m_path, 1);
    pathRow->addWidget(browse);

    m_iconPreview->setFixedSize(PreviewSize, PreviewSize);
    m_iconName->setMinimumWidth(80);
    m_iconName->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    auto *chooseIcon = new QPushButton(tr("C&hoose…"), this);
    connect(chooseIcon, &QPushButton::clicked, this, &FolderDialog::chooseIcon);
    auto *findIcon = new QPushButton(tr("&Find in folder…"), this);
    findIcon->setToolTip(tr("Looks in the folder for images named like an icon or a logo"));
    connect(findIcon, &QPushButton::clicked, this, &FolderDialog::findIcon);
    connect(m_removeIcon, &QPushButton::clicked, this, [this] { setIconPath({}); });
    auto *iconRow = new QHBoxLayout;
    iconRow->addWidget(m_iconPreview);
    iconRow->addWidget(m_iconName, 1);
    iconRow->addWidget(chooseIcon);
    iconRow->addWidget(findIcon);
    iconRow->addWidget(m_removeIcon);
    m_placeholderColor = folder.placeholderColor.isValid() ? folder.placeholderColor.toRgb()
                                                           : QColor();
    setIconPath(folder.iconFilePath());

    connect(m_placeholderButton, &QPushButton::clicked, this, [this] {
        const QColor initial = m_placeholderColor.isValid()
                                   ? m_placeholderColor
                                   : FolderIcon::defaultPlaceholderColor(palette());
        const QColor color = QColorDialog::getColor(initial, this, tr("Placeholder colour"));
        if (color.isValid())
            setPlaceholderColor(color);
    });
    m_placeholderButton->setToolTip(tr("Choose the colour"));
    m_placeholderReset->setToolTip(tr("A shade of the row background"));
    connect(m_placeholderReset, &QPushButton::clicked, this, [this] { setPlaceholderColor({}); });
    auto *placeholderRow = new QHBoxLayout;
    placeholderRow->addWidget(m_placeholderButton);
    placeholderRow->addWidget(m_placeholderReset);
    placeholderRow->addStretch(1);

    auto *form = new QFormLayout;
    // macOS keeps fields at their size hint by default, which leaves the text fields narrow.
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->addRow(tr("&Name:"), m_name);
    // A row given a layout gets no buddy, and the label would show its '&'.
    auto *pathLabel = new QLabel(tr("&Path:"), this);
    pathLabel->setBuddy(m_path);
    form->addRow(pathLabel, pathRow);
    auto *iconLabel = new QLabel(tr("&Icon:"), this);
    iconLabel->setBuddy(chooseIcon);
    form->addRow(iconLabel, iconRow);
    auto *placeholderLabel = new QLabel(tr("Placeholder &colour:"), this);
    placeholderLabel->setBuddy(m_placeholderButton);
    placeholderLabel->setToolTip(tr("The box shown when the folder has no icon"));
    form->addRow(placeholderLabel, placeholderRow);

    for (const Action &a : store->actions()) {
        const QString label = a.allFolders ? a.name : tr("%1 (optional)").arg(a.name);
        auto *item = new QListWidgetItem(label, m_globalActions);
        item->setData(IdRole, a.id);
        item->setToolTip(a.command);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(FolderStore::isShown(a, folder) ? Qt::Checked : Qt::Unchecked);
    }
    m_globalActions->setMaximumHeight(140);
    ItemCheckStyle::apply(m_globalActions);
    auto *globalBox = new QGroupBox(tr("&Library actions shown on this folder"), this);
    auto *globalLayout = new QVBoxLayout(globalBox);
    globalLayout->addWidget(m_globalActions);

    m_customActions->setActions(folder.customActions);
    auto *customBox = new QGroupBox(tr("Actions for this folder only"), this);
    auto *customLayout = new QVBoxLayout(customBox);
    customLayout->addWidget(m_customActions);
    auto *help = new QLabel(ActionTableEditor::helpText(), customBox);
    help->setWordWrap(true);
    customLayout->addWidget(help);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(globalBox);
    layout->addWidget(customBox, 1);
    layout->addWidget(buttons);

    // The wrapped help text makes the height depend on the width, which the layout's minimum
    // size does not cover, so a fixed height can squeeze the action table's buttons.
    constexpr int width = 640;
    resize(width, std::max(520, layout->totalHeightForWidth(width)));
}

QString FolderDialog::folderPath() const
{
    return QDir::cleanPath(QDir::fromNativeSeparators(m_path->text().trimmed()));
}

void FolderDialog::setIconPath(const QString &path)
{
    m_iconPath = path.isEmpty() ? QString() : QDir::cleanPath(QDir::fromNativeSeparators(path));
    m_iconName->setText(m_iconPath.isEmpty() ? tr("No icon") : QFileInfo(m_iconPath).fileName());
    m_iconName->setToolTip(QDir::toNativeSeparators(m_iconPath));
    m_removeIcon->setEnabled(!m_iconPath.isEmpty());
    updatePreview();
}

void FolderDialog::setPlaceholderColor(const QColor &color)
{
    m_placeholderColor = color.isValid() ? color.toRgb() : QColor();
    updatePreview();
}

void FolderDialog::updatePreview()
{
    const QColor placeholder = m_placeholderColor.isValid()
                                   ? m_placeholderColor
                                   : FolderIcon::defaultPlaceholderColor(palette());
    const qreal dpr = devicePixelRatioF();
    QPixmap preview(QSize(PreviewSize, PreviewSize) * dpr);
    preview.setDevicePixelRatio(dpr);
    preview.fill(Qt::transparent);
    {
        QPainter painter(&preview);
        FolderIcon::paint(&painter, QRect(0, 0, PreviewSize, PreviewSize), m_iconPath, placeholder,
                          dpr);
    }
    m_iconPreview->setPixmap(preview);

    const int side = fontMetrics().height();
    QPixmap swatch(QSize(side, side) * dpr);
    swatch.setDevicePixelRatio(dpr);
    swatch.fill(Qt::transparent);
    {
        QPainter painter(&swatch);
        FolderIcon::paint(&painter, QRect(0, 0, side, side), QString(), placeholder, dpr);
    }
    m_placeholderButton->setIcon(QIcon(swatch));
    m_placeholderButton->setIconSize(QSize(side, side));
    m_placeholderButton->setText(m_placeholderColor.isValid() ? m_placeholderColor.name()
                                                              : tr("Automatic"));
    m_placeholderReset->setEnabled(m_placeholderColor.isValid());
}

void FolderDialog::chooseIcon()
{
    QStringList patterns;
    for (const QString &suffix : IconFinder::readableSuffixes())
        patterns.append(QStringLiteral("*.") + suffix);
    patterns.append(QStringLiteral("*.xml"));  // Android vector drawables and adaptive icons
    const QString start = m_iconPath.isEmpty() ? folderPath() : QFileInfo(m_iconPath).absolutePath();
    const QString file = QFileDialog::getOpenFileName(
        this, tr("Choose icon"), start,
        tr("Images (%1)").arg(patterns.join(QLatin1Char(' '))) + QStringLiteral(";;")
            + tr("All files (*)"));
    if (file.isEmpty())
        return;
    if (FolderIcon::pixmap(file, PreviewSize, devicePixelRatioF()).isNull()) {
        QMessageBox::warning(this, windowTitle(),
                             tr("favdir cannot read %1 as an image.")
                                 .arg(QDir::toNativeSeparators(file)));
        return;
    }
    setIconPath(file);
}

void FolderDialog::findIcon()
{
    const QString dir = folderPath();
    if (dir.isEmpty() || !QFileInfo(dir).isDir()) {
        QMessageBox::warning(this, windowTitle(), tr("The path is not an existing folder."));
        m_path->setFocus();
        return;
    }
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const QStringList found = IconFinder::find(dir);
    QApplication::restoreOverrideCursor();
    if (found.isEmpty()) {
        QMessageBox::information(this, windowTitle(),
                                 tr("favdir found no image in this folder that looks like an icon. "
                                    "Use Choose… to pick one."));
        return;
    }
    IconPickerDialog picker(dir, found, this);
    if (picker.exec() == QDialog::Accepted && !picker.path().isEmpty())
        setIconPath(picker.path());
}

Folder FolderDialog::folder() const
{
    Folder f = m_folder;
    f.name = m_name->text().trimmed();
    f.path = folderPath();
    f.icon.clear();
    if (!m_iconPath.isEmpty()) {
        // Relative when the icon is inside the folder, so it follows the folder.
        const QString relative = QDir(f.path).relativeFilePath(m_iconPath);
        const bool inside = !f.path.isEmpty() && QDir::isRelativePath(relative)
                            && !relative.startsWith(QLatin1String("../"))
                            && relative != QLatin1String("..");
        f.icon = inside ? relative : m_iconPath;
    }
    f.placeholderColor = m_placeholderColor;
    f.disabledActions.clear();
    f.addedActions.clear();
    for (int i = 0; i < m_globalActions->count(); ++i) {
        const QListWidgetItem *item = m_globalActions->item(i);
        const QUuid id = item->data(IdRole).toUuid();
        const bool checked = item->checkState() == Qt::Checked;
        const auto &library = m_store->actions();
        const auto action = std::find_if(library.cbegin(), library.cend(),
                                         [&id](const Action &a) { return a.id == id; });
        if (action == library.cend())
            continue;
        if (action->allFolders && !checked)
            f.disabledActions.append(id);
        else if (!action->allFolders && checked)
            f.addedActions.append(id);
    }
    f.customActions = m_customActions->actions();
    return f;
}

void FolderDialog::accept()
{
    const Folder f = folder();
    if (f.path.isEmpty() || !QFileInfo(f.path).isDir()) {
        QMessageBox::warning(this, windowTitle(), tr("The path is not an existing folder."));
        m_path->setFocus();
        return;
    }
    const Folder *other = m_store->folderWithPath(f.path);
    if (other && other->id != f.id) {
        QMessageBox::warning(this, windowTitle(),
                             tr("%1 already has this path.").arg(other->name));
        m_path->setFocus();
        return;
    }
    if (f.name.isEmpty()) {
        const QString base = QFileInfo(f.path).fileName();
        m_name->setText(base.isEmpty() ? QDir::toNativeSeparators(f.path) : base);
    }
    QDialog::accept();
}
