#include "TestMode.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QSettings>

namespace {

QString s_folder;    // clean, absolute; empty when off
QString s_dataFile;

QString absolute(const QString &path)
{
    return QDir::cleanPath(QFileInfo(path).absoluteFilePath());
}

} // namespace

namespace TestMode {

void setUp(const QString &dataFolder)
{
    const QString envFile = qEnvironmentVariable("FAVDIR_DATA_FILE");
    if (!dataFolder.isEmpty()) {
        s_folder = absolute(dataFolder);
        s_dataFile = envFile.isEmpty() ? s_folder + QStringLiteral("/favdir.json") : absolute(envFile);
    } else if (!envFile.isEmpty()) {
        s_dataFile = absolute(envFile);
        s_folder = QFileInfo(s_dataFile).absolutePath();
    } else {
        s_folder.clear();
        s_dataFile.clear();
        return;
    }
    QDir().mkpath(s_folder);
    // Every QSettings() made from now on is an INI file in the folder, never the installed
    // copy's registry keys or plist.
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, s_folder);
}

bool isOn()
{
    return !s_folder.isEmpty();
}

QString folder()
{
    return QDir::toNativeSeparators(s_folder);
}

QString dataFile()
{
    return s_dataFile;
}

QString instanceKey()
{
    return s_folder.toLower();
}

QString appTitle()
{
    return isOn() ? QCoreApplication::translate("TestMode", "favdir (test: %1)").arg(folder())
                  : QStringLiteral("favdir");
}

} // namespace TestMode
