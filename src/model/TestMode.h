#pragma once

#include <QString>

// Test mode: a copy of favdir that keeps its data elsewhere and runs beside the installed one.
// `--data <folder>` turns it on, and so does FAVDIR_DATA_FILE alone (with that file's folder).
// The data file and every QSettings value (window geometry, update checks) then live in the
// folder, the single-instance lock includes it, and the window says so.
namespace TestMode {

// Turns test mode on for `dataFolder` (from --data; may be empty) or FAVDIR_DATA_FILE, and points
// QSettings at an INI file in the folder. Call before anything reads QSettings.
void setUp(const QString &dataFolder);
bool isOn();
// The folder, with native separators, for the window title; empty when off.
QString folder();
// The data file to load: FAVDIR_DATA_FILE, else favdir.json in the folder; empty when off.
QString dataFile();
// Tells this copy's single-instance lock from the installed one's and other test copies'; empty
// when off, so the installed copy's lock stays the same.
QString instanceKey();
// "favdir", or "favdir (test: <folder>)", for the window title and the tray.
QString appTitle();

} // namespace TestMode
