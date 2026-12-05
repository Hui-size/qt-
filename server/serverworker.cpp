#include "serverworker.h"
#include "../common/protocol.h"

#include <QFutureWatcher>
#include <QJsonArray>
#include <QTimer>
#include <QtConcurrentRun>

namespace {
constexpr int MaxConnections = 64;
constexpr qint64 MaxPendingOutput = 1024 * 1024;
}

ServerWorker::ServerWorker()
{
    m_parsePool.setMaxThreadCount(4);
}

void ServerWorker::start(const QString &address, quint16 port)
{
    if (m_server && m_server->isListening())
        return;

    QHostAddress bindAddress;
    if (!bindAddress.setAddress(address)) {
        const QString reason = tr("启动失败，监听地址必须是有效的 IPv4 或 IPv6 地址。");
        log(reason);
        emit listeningChanged(false, reason);
        return;
    }

    if (!m_server) {
        m_server = new QTcpServer(this);
        connect(m_server, &QTcpServer::newConnection, this, &ServerWorker::acceptConnections);
        connect(m_server, &QTcpServer::acceptError, this, [this](QAbstractSocket::SocketError) {
            log(tr("接受连接失败：%1").arg(m_server->errorString()));
        });
    }
    if (!m_server->listen(bindAddress, port)) {
        const QString reason = tr("启动失败：%1").arg(m_server->errorString());
        log(reason);
        emit listeningChanged(false, reason);
        return;
    }
    const QString status = tr("正在监听 %1  端口 %2").arg(address).arg(m_server->serverPort());
    log(status);
    emit listeningChanged(true, status);
}

void ServerWorker::stop()
{
    if (!m_server || !m_server->isListening())
        return;

    m_server->close();
    m_parseQueue.clear();
    const auto sockets = m_peers.keys();
    m_peers.clear();
    m_users.clear();
    for (QTcpSocket *socket : sockets) {
        socket->disconnect(this);
        socket->abort();
        socket->deleteLater();
    }
    emit onlineChanged(0);
    const QString status = tr("服务已停止");
    log(tr("%1，已关闭 %2 个客户端连接").arg(status).arg(sockets.size()));
    emit listeningChanged(false, status);
}

void ServerWorker::acceptConnections()
{
    while (QTcpSocket *socket = m_server->nextPendingConnection()) {
        if (m_peers.size() >= MaxConnections) {
            socket->write(Protocol::encode({
                {"type", "error"}, {"reason", tr("服务器已满，请稍后再试。")}
            }));
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            socket->disconnectFromHost();
            QTimer::singleShot(2000, socket, &QObject::deleteLater);
            continue;
        }
        socket->setReadBufferSize(2 * Protocol::FrameLimit);
        const QString address = QStringLiteral("%1:%2")
                                    .arg(socket->peerAddress().toString()).arg(socket->peerPort());
        m_peers.insert(socket, Peer{{}, address});
        log(tr("接受连接 %1").arg(address));

        connect(socket, &QTcpSocket::readyRead, this, [this, socket] { schedule(socket); });
        connect(socket, &QTcpSocket::disconnected, this, [this, socket] { removePeer(socket); });
        QTimer::singleShot(10000, socket, [this, socket] {
            const auto peer = m_peers.constFind(socket);
            if (peer != m_peers.cend() && peer->name.isEmpty() && !peer->leaving)
                reject(socket, tr("登录超时。"));
        });
        schedule(socket);
    }
}

void ServerWorker::schedule(QTcpSocket *socket)
{
    auto peer = m_peers.find(socket);
    if (peer == m_peers.end() || peer->scheduled || peer->leaving)
        return;
    if (!socket->canReadLine() && socket->bytesAvailable() < Protocol::FrameLimit)
        return;

    peer->scheduled = true;
    m_parseQueue.enqueue(socket);
    parseReadyFrames();
}

void ServerWorker::parseReadyFrames()
{
    while (!m_parseQueue.isEmpty() && m_parseSlots.tryAcquire()) {
        const QPointer<QTcpSocket> socket = m_parseQueue.dequeue();
        if (!socket || !m_peers.contains(socket) || m_peers.value(socket).leaving) {
            m_parseSlots.release();
            continue;
        }

        const QByteArray frame = socket->readLine(Protocol::FrameLimit + 1);
        if (!frame.endsWith('\n') || frame.size() > Protocol::FrameLimit) {
            m_parseSlots.release();
            reject(socket, tr("数据帧过长。"));
            continue;
        }

        // The pool sees only the frame bytes. All socket and roster work stays here.
        auto *watcher = new QFutureWatcher<QJsonObject>(this);
        connect(watcher, &QFutureWatcher<QJsonObject>::finished, this, [this, watcher, socket] {
            m_parseSlots.release();
            if (socket && m_peers.contains(socket)) {
                m_peers[socket].scheduled = false;
                if (!m_peers.value(socket).leaving)
                    handleFrame(socket, watcher->result());
                if (socket)
                    schedule(socket);
            }
            watcher->deleteLater();
            parseReadyFrames();
        });
        watcher->setFuture(QtConcurrent::run(&m_parsePool, [frame] { return Protocol::decode(frame); }));
    }
}

void ServerWorker::handleFrame(QTcpSocket *socket, const QJsonObject &message)
{
    const QString type = message.value("type").toString();
    if (type == "login" && m_peers.value(socket).name.isEmpty()) {
        const QString name = message.value("name").toString().trimmed();
        bool valid = !name.isEmpty() && name.size() <= Protocol::NameLimit;
        for (QChar character : name)
            valid = valid && character.isPrint();
        if (!valid || m_users.contains(name)) {
            reject(socket, valid ? tr("昵称已被使用。") : tr("请输入 1 至 %1 个可显示字符作为昵称。")
                                                           .arg(Protocol::NameLimit));
            return;
        }
        if (!send(socket, {{"type", "welcome"}, {"name", name}}))
            return;
        m_peers[socket].name = name;
        m_users.insert(name, socket);
        log(tr("%1 加入聊天室，在线 %2 人").arg(name).arg(m_users.size()));
        publishUsers();
        return;
    }

    const QString name = m_peers.value(socket).name;
    if (name.isEmpty()) {
        reject(socket, tr("请先登录，或检查 JSON 消息格式。"));
        return;
    }

    if (type == "logout") {
        m_peers[socket].leaving = true;
        m_peers[socket].loggedOut = true;
        socket->disconnectFromHost();
        return;
    }
    if (type != "chat") {
        send(socket, {{"type", "error"}, {"reason", tr("无法识别的消息。")}});
        return;
    }

    const QString text = message.value("text").toString().trimmed();
    if (text.isEmpty() || text.size() > Protocol::MessageLimit) {
        send(socket, {{"type", "error"}, {"reason", tr("消息长度须为 1 至 %1 个字符。")
                                                     .arg(Protocol::MessageLimit)}});
        return;
    }
    const QString target = message.value("to").toString();
    QTcpSocket *recipient = target.isEmpty() ? nullptr : m_users.value(target);
    if (!target.isEmpty() && (!recipient || recipient == socket || m_peers.value(recipient).leaving)) {
        send(socket, {{"type", "error"}, {"reason", tr("该私聊对象已离线或不可用。")}});
        return;
    }

    const quint64 number = ++m_messageNumber;
    const QJsonObject event{
        {"type", "chat"}, {"from", name}, {"to", target}, {"text", text},
        {"time", QDateTime::currentDateTime().toString("HH:mm:ss")},
        {"id", QString::number(number)}
    };
    if (recipient) {
        if (send(recipient, event)) {
            send(socket, event);
            log(tr("#%1 私聊 %2 → %3").arg(number).arg(name, target));
        } else {
            send(socket, {{"type", "error"}, {"reason", tr("私聊发送失败，对方连接不可用。")}});
        }
    } else {
        const int queued = broadcast(event);
        log(tr("#%1 广播 %2，写入 %3 个连接").arg(number).arg(name).arg(queued));
    }
}

void ServerWorker::removePeer(QTcpSocket *socket)
{
    const Peer peer = m_peers.take(socket);
    socket->deleteLater();
    if (peer.name.isEmpty()) {
        log(tr("未登录连接关闭 %1").arg(peer.address));
        return;
    }
    m_users.remove(peer.name);
    log(tr("%1 %2，在线 %3 人").arg(peer.name, peer.loggedOut ? tr("主动退出") : tr("连接中断"))
                                .arg(m_users.size()));
    publishUsers();
}

void ServerWorker::publishUsers()
{
    QStringList names = m_users.keys();
    names.sort(Qt::CaseSensitive);
    broadcast({{"type", "users"}, {"names", QJsonArray::fromStringList(names)}});
    emit onlineChanged(static_cast<int>(names.size()));
}

int ServerWorker::broadcast(const QJsonObject &message)
{
    int queued = 0;
    for (QTcpSocket *socket : std::as_const(m_users))
        queued += send(socket, message);
    return queued;
}

bool ServerWorker::send(QTcpSocket *socket, const QJsonObject &message)
{
    auto &peer = m_peers[socket];
    if (peer.leaving || socket->state() != QAbstractSocket::ConnectedState)
        return false;

    const QByteArray frame = Protocol::encode(message);
    if (socket->bytesToWrite() + frame.size() <= MaxPendingOutput
        && socket->write(frame) == frame.size()) {
        return true;
    }

    peer.leaving = true;
    log(tr("发送失败或积压过多，关闭连接 %1").arg(peer.address));
    QMetaObject::invokeMethod(socket, &QTcpSocket::abort, Qt::QueuedConnection);
    return false;
}

void ServerWorker::reject(QTcpSocket *socket, const QString &reason)
{
    log(tr("拒绝连接 %1，%2").arg(m_peers.value(socket).address, reason));
    send(socket, {{"type", "error"}, {"reason", reason}});
    m_peers[socket].leaving = true;
    socket->disconnectFromHost();
    QTimer::singleShot(2000, socket, &QTcpSocket::abort);
}

void ServerWorker::log(const QString &message)
{
    emit logAdded(tr("[%1] %2").arg(QDateTime::currentDateTime().toString("HH:mm:ss.zzz"), message));
}
