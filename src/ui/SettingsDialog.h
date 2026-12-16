#pragma once

#include "model/FolderStore.h"

#include <QDialog>

class QCheckBox;
class QKeySequenceEdit;
class QPushButton;

class SettingsDialog : public QDialog
{
    Q_OBJECT

public:
    // `hotkeyError` describes why the current hotkey could not be registered, if it failed.
    SettingsDialog(const Settings &settings, const QString &hotkeyError, bool trayAvailable,
                   QWidget *parent = nullptr);

    Settings settings() const;

    // Whether favdir should start at sign-in. Only meaningful when LoginItem::isSupported().
    bool startAtSignIn() const;

    // The colour chosen for icon placeholders; invalid means automatic.
    QColor placeholderColor() const { return m_placeholderColor; }
    void setPlaceholderColor(const QColor &color);

private:
    Settings m_original;
    QColor m_placeholderColor;
    QPushButton *m_placeholderButton;
    QPushButton *m_placeholderReset;
    QKeySequenceEdit *m_hotkey;
    QCheckBox *m_closeToTray;
    QCheckBox *m_startAtSignIn;
    QCheckBox *m_checkForUpdates;
};
