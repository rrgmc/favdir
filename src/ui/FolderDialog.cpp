#include "FolderDialog.h"

#include "ActionIconDialog.h"
#include "ActionTableEditor.h"
#include "FolderIcon.h"
#include "IconPickerDialog.h"
#include "ItemCheckStyle.h"
#include "model/FolderStore.h"
#include "model/IconFinder.h"
#include "model/IconLibrary.h"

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
    auto *bundledIcon = new QPushButton(tr("Bun&dled…"), this);
    bundledIcon->setToolTip(tr("Lists the icons and brand logos that come with favdir"));
    connect(bundledIcon, &QPushButton::clicked, this, &FolderDialog::chooseBundledIcon);
    auto *iconFile = new QPushButton(tr("C&hoose file…"), this);
    connect(iconFile, &QPushButton::clicked, this, &FolderDialog::chooseIconFile);
    auto *findIcon = new QPushButton(tr("&Find in folder…"), this);
    findIcon->setToolTip(tr("Looks in the folder for images named like an icon or a logo"));
    connect(findIcon, &QPushButton::clicked, this, &FolderDialog::findIcon);
    connect(m_removeIcon, &QPushButton::clicked, this, [this] { setIconSource({}); });
    auto *iconRow = new QHBoxLayout;
    iconRow->addWidget(m_iconPreview);
    iconRow->addWidget(m_iconName, 1);
    iconRow->addWidget(bundledIcon);
    iconRow->addWidget(iconFile);
    iconRow->addWidget(findIcon);
    iconRow->addWidget(m_removeIcon);
    m_placeholderColor = folder.placeholderColor.isValid() ? folder.placeholderColor.toRgb()
                                                           : QColor();
    setIconSource(folder.iconSource());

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
    iconLabel->setBuddy(bundledIcon);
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

void FolderDialog::setIconSource(const QString &source)
{
    if (source.isEmpty() || IconLibrary::isId(source)) {
        m_iconSource = source;
        const IconLibrary::Icon *icon = IconLibrary::find(source);
        // An id that is not known is from a newer version, and is kept.
        m_iconName->setText(source.isEmpty() ? tr("No icon") : icon ? icon->title : source);
        m_iconName->setToolTip({});
    } else {
        m_iconSource = QDir::cleanPath(QDir::fromNativeSeparators(source));
        m_iconName->setText(QFileInfo(m_iconSource).fileName());
        m_iconName->setToolTip(QDir::toNativeSeparators(m_iconSource));
    }
    m_removeIcon->setEnabled(!m_iconSource.isEmpty());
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
        FolderIcon::paint(&painter, QRect(0, 0, PreviewSize, PreviewSize), m_iconSource, placeholder,
                          palette().color(QPalette::WindowText), palette().color(QPalette::Window),
                          dpr);
    }
    m_iconPreview->setPixmap(preview);

    const int side = fontMetrics().height();
    QPixmap swatch(QSize(side, side) * dpr);
    swatch.setDevicePixelRatio(dpr);
    swatch.fill(Qt::transparent);
    {
        QPainter painter(&swatch);
        FolderIcon::paint(&painter, QRect(0, 0, side, side), QString(), placeholder, {}, {}, dpr);
    }
    m_placeholderButton->setIcon(QIcon(swatch));
    m_placeholderButton->setIconSize(QSize(side, side));
    m_placeholderButton->setText(m_placeholderColor.isValid() ? m_placeholderColor.name()
                                                              : tr("Automatic"));
    m_placeholderReset->setEnabled(m_placeholderColor.isValid());
}

void FolderDialog::chooseBundledIcon()
{
    ActionIconDialog dialog(IconLibrary::isId(m_iconSource) ? m_iconSource : QString(), this);
    if (dialog.exec() == QDialog::Accepted)
        setIconSource(dialog.iconId());
}

void FolderDialog::chooseIconFile()
{
    QStringList patterns;
    for (const QString &suffix : IconFinder::readableSuffixes())
        patterns.append(QStringLiteral("*.") + suffix);
    patterns.append(QStringLiteral("*.xml"));  // Android vector drawables and adaptive icons
    const bool hasFile = !m_iconSource.isEmpty() && !IconLibrary::isId(m_iconSource);
    const QString start = hasFile ? QFileInfo(m_iconSource).absolutePath() : folderPath();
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
    setIconSource(file);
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
                                    "Use Bundled… or Choose file… to pick one."));
        return;
    }
    IconPickerDialog picker(dir, found, {}, this);
    if (picker.exec() == QDialog::Accepted && !picker.path().isEmpty())
        setIconSource(picker.path());
}

Folder FolderDialog::folder() const
{
    Folder f = m_folder;
    f.name = m_name->text().trimmed();
    f.path = folderPath();
    // Relative when the icon is inside the folder, so it follows the folder.
    f.setIconSource(m_iconSource);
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
