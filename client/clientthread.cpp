#include "clientthread.h"
#include "../common/protocol.h"

#include <QJsonArray>
#include <QTcpSocket>
#include <QTimer>

void ClientThread::run()
{
    QTcpSocket socket;
    QTimer timer;
    bool active = false;
    bool joined = false;
    bool leaving = false;
    QString reason;

    timer.setSingleShot(true);
    socket.setReadBufferSize(2 * Protocol::FrameLimit);

    const auto goOffline = [&](const QString &text) {
        if (!active)
            return;
        active = false;
        joined = false;
        leaving = false;
        timer.stop();
        emit offline(text);
    };
    const auto abort = [&](const QString &text) {
        goOffline(text);
        socket.abort();
    };
    const auto send = [&](const QJsonObject &object) {
        const QByteArray frame = Protocol::encode(object);
        if (socket.bytesToWrite() + frame.size() > 1024 * 1024
            || socket.write(frame) != frame.size()) {
            abort(tr("发送失败，连接已关闭。"));
        }
    };

    connect(this, &ClientThread::joinRequested, &socket,
            [&](const QString &host, quint16 port, const QString &name) {
        if (active)
            return;
        active = true;
        reason.clear();
        socket.setProperty("name", name);
        timer.start(8000);
        socket.connectToHost(host, port);
    }, Qt::QueuedConnection);

    connect(this, &ClientThread::leaveRequested, &socket, [&] {
        if (!active)
            return;
        if (!joined) {
            abort(tr("连接已取消。"));
            return;
        }
        leaving = true;
        timer.start(2000);
        send({{"type", "logout"}});
    }, Qt::QueuedConnection);

    connect(this, &ClientThread::chatRequested, &socket, [&](const QString &text, const QString &target) {
        if (joined && !leaving)
            send({{"type", "chat"}, {"text", text}, {"to", target}});
    }, Qt::QueuedConnection);

    connect(&timer, &QTimer::timeout, &socket, [&] {
        abort(leaving ? tr("已退出聊天室。") : tr("连接或登录超时，请检查地址和端口。"));
    });
    connect(&socket, &QTcpSocket::connected, &socket, [&] {
        send({{"type", "login"}, {"name", socket.property("name").toString()}});
    });
    connect(&socket, &QTcpSocket::disconnected, &socket, [&] {
        if (!reason.isEmpty())
            goOffline(reason);
        else
            goOffline(leaving ? tr("已退出聊天室。") : tr("服务器已断开，可重新连接。"));
    });
    connect(&socket, &QTcpSocket::errorOccurred, &socket, [&](QAbstractSocket::SocketError error) {
        if (!active || error == QAbstractSocket::RemoteHostClosedError)
            return;
        const QString text = leaving ? tr("已退出聊天室。")
            : (joined ? tr("网络连接中断：%1") : tr("连接失败：%1")).arg(socket.errorString());
        abort(reason.isEmpty() ? text : reason);
    });
    connect(&socket, &QTcpSocket::readyRead, &socket, [&] {
        while (active && socket.canReadLine()) {
            const QByteArray frame = socket.readLine(Protocol::FrameLimit + 1);
            const QJsonObject object = Protocol::decode(frame);
            if (frame.size() > Protocol::FrameLimit || object.isEmpty()) {
                abort(tr("服务器返回了无效数据，连接已关闭。"));
                return;
            }
            const QString type = object.value("type").toString();
            if (type == "welcome" && !joined) {
                joined = true;
                timer.stop();
                emit welcomed(object.value("name").toString());
            } else if (type == "users" && joined) {
                QStringList names;
                const QJsonArray items = object.value("names").toArray();
                for (const QJsonValue &item : items)
                    names.append(item.toString());
                emit usersChanged(names);
            } else if (type == "chat" && joined) {
                emit messageReceived(object.value("time").toString(), object.value("from").toString(),
                                     object.value("to").toString(), object.value("text").toString());
            } else if (type == "error") {
                const QString text = object.value("reason").toString();
                if (joined)
                    emit noticeReceived(text);
                else if (!text.isEmpty())
                    reason = text;
            }
        }
        if (active && socket.bytesAvailable() >= Protocol::FrameLimit)
            abort(tr("服务器数据帧过长，连接已关闭。"));
    });

    emit ready();
    exec();
    socket.disconnect(&socket);
    socket.abort();
}
