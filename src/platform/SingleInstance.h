#pragma once

#include <QObject>
#include <QString>

class QLocalServer;

// Keeps favdir to one running copy per user. The first instance listens on a local socket;
// later ones send it a message (InstanceMessage: show the window, or select a folder) and exit.
class SingleInstance : public QObject
{
    Q_OBJECT

public:
    explicit SingleInstance(QObject *parent = nullptr);

    // Returns true when this is the first instance. Otherwise sends `message` to the running
    // instance and returns false.
    bool start(const QByteArray &message);

signals:
    void showRequested();
    void selectRequested(const QString &path);

private:
    QString m_name;
    QLocalServer *m_server = nullptr;
};
