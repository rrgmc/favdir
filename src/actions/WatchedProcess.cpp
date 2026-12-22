#include "WatchedProcess.h"

#include <QCoreApplication>
#include <QProcess>
#include <QTemporaryFile>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace WatchedProcess {

namespace {
constexpr qsizetype MaxLineLength = 300;

// A closed temporary file for the process to write to, deleted with it. Null if none can be made.
QTemporaryFile *outputFile(QProcess *process)
{
    auto *file = new QTemporaryFile(process);
    if (!file->open()) {
        delete file;
        return nullptr;
    }
    file->close();
    return file;
}

QString readAll(QTemporaryFile *file)
{
    return file && file->open() ? QString::fromLocal8Bit(file->readAll()) : QString();
}
} // namespace

// Output goes to files, not pipes, so a command that outlives favdir cannot fail writing to a
// closed pipe. The QProcess has no parent and is deleted only when the command ends: deleting a
// running QProcess kills it, and the command must survive favdir quitting.
bool start(QProcess *process, Output output, const Handler &onFinished, QString *error)
{
    process->setStandardInputFile(QProcess::nullDevice());
    QTemporaryFile *stdoutFile = output == Output::Keep ? outputFile(process) : nullptr;
    process->setStandardOutputFile(stdoutFile ? stdoutFile->fileName() : QProcess::nullDevice());
    QTemporaryFile *stderrFile = outputFile(process);
    if (stderrFile)
        process->setStandardErrorFile(stderrFile->fileName());
#ifdef Q_OS_WIN
    process->setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *args) {
        args->flags |= CREATE_NO_WINDOW;
    });
#endif

    QObject::connect(process, &QProcess::finished, process,
                     [process, stdoutFile, stderrFile, onFinished](int code,
                                                                   QProcess::ExitStatus status) {
                         process->deleteLater();
                         if (onFinished)
                             onFinished({status == QProcess::CrashExit, code, readAll(stdoutFile),
                                         readAll(stderrFile)});
                     });

    process->start();
    if (process->waitForStarted())
        return true;
    if (error)
        *error = QCoreApplication::translate("ActionRunner", "\"%1\" could not be started: %2")
                     .arg(process->program(), process->errorString());
    delete process;
    return false;
}

QString oneLine(const QString &text)
{
    QString line = text.simplified();
    if (line.size() > MaxLineLength)
        line = line.left(MaxLineLength - 1) + QChar(0x2026);
    return line;
}

} // namespace WatchedProcess
