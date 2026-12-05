#pragma once

#include <QThread>
#include <QStringList>

class ClientThread : public QThread
{
    Q_OBJECT

signals:
    // Commands are delivered to the socket constructed inside run().
    void joinRequested(const QString &host, quint16 port, const QString &name);
    void leaveRequested();
    void chatRequested(const QString &text, const QString &target);

    void ready();
    void welcomed(const QString &name);
    void offline(const QString &reason);
    void usersChanged(const QStringList &users);
    void messageReceived(const QString &time, const QString &sender,
                         const QString &target, const QString &text);
    void noticeReceived(const QString &text);

protected:
    void run() override;
};
