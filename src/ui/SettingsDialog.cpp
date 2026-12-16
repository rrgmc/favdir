#include "SettingsDialog.h"

#include "FolderIcon.h"
#include "LoginItem.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>

SettingsDialog::SettingsDialog(const Settings &settings, const QString &hotkeyError,
                               bool trayAvailable, QWidget *parent)
    : QDialog(parent)
    , m_original(settings)
    , m_placeholderButton(new QPushButton(this))
    , m_placeholderReset(new QPushButton(tr("Use &automatic"), this))
    , m_hotkey(new QKeySequenceEdit(this))
    , m_closeToTray(new QCheckBox(tr("&Closing the window keeps favdir running in the tray"), this))
    , m_startAtSignIn(new QCheckBox(tr("&Start favdir when I sign in"), this))
    , m_checkForUpdates(new QCheckBox(tr("Check for &updates once a day"), this))
{
    setWindowTitle(tr("Settings"));

    m_hotkey->setMaximumSequenceLength(1);
    m_hotkey->setKeySequence(QKeySequence::fromString(settings.hotkey, QKeySequence::PortableText));
    auto *clear = new QPushButton(tr("C&lear"), this);
    connect(clear, &QPushButton::clicked, m_hotkey, &QKeySequenceEdit::clear);
    auto *hotkeyRow = new QHBoxLayout;
    hotkeyRow->addWidget(m_hotkey, 1);
    hotkeyRow->addWidget(clear);

    auto *form = new QFormLayout;
    // macOS keeps fields at their size hint by default, which leaves the text fields narrow.
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    // A row given a layout gets no buddy, and the label would show its '&'.
    auto *hotkeyLabel = new QLabel(tr("Global &hotkey:"), this);
    hotkeyLabel->setBuddy(m_hotkey);
    form->addRow(hotkeyLabel, hotkeyRow);
    if (!hotkeyError.isEmpty()) {
        auto *error = new QLabel(hotkeyError, this);
        error->setWordWrap(true);
        QPalette pal = error->palette();
        pal.setColor(QPalette::WindowText, QColor(0xc0, 0x30, 0x30));
        error->setPalette(pal);
        form->addRow(QString(), error);
    }
    auto *hint = new QLabel(tr("Shows or hides favdir from any application. "
                               "Use a combination with Ctrl, Alt or Win/⌘."),
                            this);
    hint->setWordWrap(true);
    form->addRow(QString(), hint);

    m_closeToTray->setChecked(settings.closeToTray && trayAvailable);
    m_closeToTray->setEnabled(trayAvailable);
    form->addRow(QString(), m_closeToTray);

    // The OS holds this state, so read it each time rather than storing it in Settings.
    if (LoginItem::isSupported()) {
        m_startAtSignIn->setChecked(LoginItem::isEnabled());
        form->addRow(QString(), m_startAtSignIn);
    } else {
        m_startAtSignIn->hide();
    }

    m_checkForUpdates->setChecked(settings.checkForUpdates);
    form->addRow(QString(), m_checkForUpdates);

    connect(m_placeholderButton, &QPushButton::clicked, this, [this] {
        const QColor initial = m_placeholderColor.isValid()
                                   ? m_placeholderColor
                                   : FolderIcon::defaultPlaceholderColor(palette());
        const QColor color = QColorDialog::getColor(initial, this, tr("Icon placeholder colour"));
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
    auto *placeholderLabel = new QLabel(tr("Icon &placeholder:"), this);
    placeholderLabel->setBuddy(m_placeholderButton);
    form->addRow(placeholderLabel, placeholderRow);
    auto *placeholderHint = new QLabel(tr("The box shown for a folder without an icon."), this);
    placeholderHint->setWordWrap(true);
    form->addRow(QString(), placeholderHint);
    setPlaceholderColor(settings.iconPlaceholderColor);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(buttons);
}

Settings SettingsDialog::settings() const
{
    // Starts from the original so settings this dialog does not show are kept.
    Settings s = m_original;
    s.hotkey = m_hotkey->keySequence().toString(QKeySequence::PortableText);
    // Without a tray the checkbox is disabled; keep the stored choice for when one appears.
    s.closeToTray = m_closeToTray->isEnabled() ? m_closeToTray->isChecked() : m_original.closeToTray;
    s.checkForUpdates = m_checkForUpdates->isChecked();
    s.iconPlaceholderColor = m_placeholderColor;
    return s;
}

void SettingsDialog::setPlaceholderColor(const QColor &color)
{
    m_placeholderColor = color.isValid() ? color.toRgb() : QColor();
    const QColor shown =
        m_placeholderColor.isValid() ? m_placeholderColor : FolderIcon::defaultPlaceholderColor(palette());
    const qreal dpr = devicePixelRatioF();
    const int side = fontMetrics().height();
    QPixmap swatch(QSize(side, side) * dpr);
    swatch.setDevicePixelRatio(dpr);
    swatch.fill(Qt::transparent);
    {
        QPainter painter(&swatch);
        FolderIcon::paint(&painter, QRect(0, 0, side, side), QString(), shown, dpr);
    }
    m_placeholderButton->setIcon(QIcon(swatch));
    m_placeholderButton->setIconSize(QSize(side, side));
    m_placeholderButton->setText(m_placeholderColor.isValid() ? m_placeholderColor.name()
                                                              : tr("Automatic"));
    m_placeholderReset->setEnabled(m_placeholderColor.isValid());
}

bool SettingsDialog::startAtSignIn() const
{
    return m_startAtSignIn->isChecked();
}
