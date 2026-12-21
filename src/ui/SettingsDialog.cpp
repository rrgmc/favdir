#include "SettingsDialog.h"

#include "LoginItem.h"
#include "model/TestMode.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

SettingsDialog::SettingsDialog(const Settings &settings, const QString &hotkeyError,
                               bool trayAvailable, QWidget *parent)
    : QDialog(parent)
    , m_original(settings)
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
    // The symbol stays out of the translated text, so the source charset cannot garble it.
    auto *hint = new QLabel(tr("Shows or hides favdir from any application. "
                               "Use a combination with Ctrl, Alt or %1.")
                                .arg(QStringLiteral("Win/⌘")),
                            this);
    hint->setWordWrap(true);
    form->addRow(QString(), hint);

    m_closeToTray->setChecked(settings.closeToTray && trayAvailable);
    m_closeToTray->setEnabled(trayAvailable);
    form->addRow(QString(), m_closeToTray);

    // The OS holds this state, so read it each time rather than storing it in Settings.
    if (LoginItem::isSupported()) {
        m_startAtSignIn->setChecked(LoginItem::isEnabled());
        // The sign-in entry starts the installed favdir: a test copy leaves it alone.
        if (TestMode::isOn()) {
            m_startAtSignIn->setEnabled(false);
            m_startAtSignIn->setToolTip(tr("Set in the installed favdir, not in a test copy"));
        }
        form->addRow(QString(), m_startAtSignIn);
    } else {
        m_startAtSignIn->hide();
    }

    m_checkForUpdates->setChecked(settings.checkForUpdates);
    form->addRow(QString(), m_checkForUpdates);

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
    return s;
}

bool SettingsDialog::startAtSignIn() const
{
    return m_startAtSignIn->isChecked();
}
