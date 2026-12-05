#pragma once

#include <QDateTime>
#include <QHash>
#include <QJsonObject>
#include <QPointer>
#include <QQueue>
#include <QSemaphore>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThreadPool>

class ServerWorker : public QObject
{
    Q_OBJECT

public:
    ServerWorker();

public slots:
    void start(const QString &address, quint16 port);
    void stop();

signals:
    void listeningChanged(bool listening, const QString &status);
    void logAdded(const QString &line);
    void onlineChanged(int count);

private:
    struct Peer {
        QString name;
        QString address;
        bool scheduled = false;
        bool leaving = false;
        bool loggedOut = false;
    };

    void acceptConnections();
    void schedule(QTcpSocket *socket);
    void parseReadyFrames();
    void handleFrame(QTcpSocket *socket, const QJsonObject &message);
    void removePeer(QTcpSocket *socket);
    void publishUsers();
    int broadcast(const QJsonObject &message);
    bool send(QTcpSocket *socket, const QJsonObject &message);
    void reject(QTcpSocket *socket, const QString &reason);
    void log(const QString &message);

    QTcpServer *m_server = nullptr;
    QHash<QTcpSocket *, Peer> m_peers;
    QHash<QString, QTcpSocket *> m_users;
    QQueue<QPointer<QTcpSocket>> m_parseQueue;
    QSemaphore m_parseSlots{8};
    QThreadPool m_parsePool;
    quint64 m_messageNumber = 0;
};
