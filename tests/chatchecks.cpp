#include "../client/clientwindow.h"
#include "../common/appearance.h"
#include "../common/protocol.h"
#include "../server/serverwindow.h"

#include <QComboBox>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>

namespace {

QStringList roster(ClientWindow &window)
{
    QStringList names;
    const auto *list = window.findChild<QListWidget *>("roster");
    for (int i = 0; i < list->count(); ++i)
        names.append(list->item(i)->data(Qt::UserRole).toString());
    return names;
}

QPushButton *button(QWidget &window, const QString &text)
{
    for (auto *entry : window.findChildren<QPushButton *>()) {
        if (entry->text() == text)
            return entry;
    }
    return nullptr;
}

QString status(QWidget &window)
{
    return window.findChild<QLabel *>("status")->text();
}

QString history(ClientWindow &window)
{
    return window.findChild<QPlainTextEdit *>("history")->toPlainText();
}

void join(ClientWindow &window, const QString &name, quint16 port)
{
    window.findChild<QSpinBox *>("port")->setValue(port);
    window.findChild<QLineEdit *>("nickname")->setText(name);
    button(window, QStringLiteral("加入聊天室"))->click();
}

void send(ClientWindow &window, const QString &text)
{
    auto *input = window.findChild<QLineEdit *>("messageInput");
    input->setText(text);
    QTest::keyClick(input, Qt::Key_Return);
}

}

class ChatChecks : public QObject
{
    Q_OBJECT

private slots:
    void sessionLifecycleAndRouting();
};

void ChatChecks::sessionLifecycleAndRouting()
{
    QTcpServer portProbe;
    QVERIFY(portProbe.listen(QHostAddress::LocalHost));
    const quint16 port = portProbe.serverPort();
    portProbe.close();

    ServerWindow server;
    ClientWindow a;
    ClientWindow b;
    ClientWindow c;
    ClientWindow duplicate;
    server.show();
    a.show();
    b.show();
    c.show();

    auto *start = button(server, QStringLiteral("启动服务"));
    auto *log = server.findChild<QPlainTextEdit *>("serverLog");
    auto *serverPort = server.findChild<QSpinBox *>();
    serverPort->setValue(port);
    QTRY_VERIFY(button(a, QStringLiteral("加入聊天室"))->isEnabled());
    join(a, "Alice", port);
    QTRY_VERIFY(status(a).contains(QStringLiteral("连接失败")));
    QVERIFY(roster(a).isEmpty());

    // A listen error must leave the server ready to try again.
    QVERIFY(portProbe.listen(QHostAddress::LocalHost, port));
    start->click();
    QTRY_VERIFY(status(server).contains(QStringLiteral("启动失败")));
    QVERIFY(start->isEnabled());
    portProbe.close();
    start->click();
    QTRY_VERIFY(status(server).contains(QStringLiteral("正在监听")));

    join(a, "Alice", port);
    join(b, QStringLiteral("小雨"), port);
    join(c, "Charlie", port);
    const QStringList all{"Alice", "Charlie", QStringLiteral("小雨")};
    QTRY_COMPARE(roster(a), all);
    QTRY_COMPARE(roster(b), all);
    QTRY_COMPARE(roster(c), all);
    qInfo("PASS: three UI clients and identical rosters");

    join(duplicate, "Alice", port);
    QTRY_VERIFY(status(duplicate).contains(QStringLiteral("昵称已被使用")));
    QVERIFY(roster(duplicate).isEmpty());

    send(a, QStringLiteral("广播测试：你好，聊天室！"));
    for (ClientWindow *window : {&a, &b, &c})
        QTRY_COMPARE(history(*window).count(QStringLiteral("广播测试：你好，聊天室！")), 1);

    auto *target = a.findChild<QComboBox *>("target");
    const int privateIndex = target->findData(QStringLiteral("小雨"));
    QVERIFY(privateIndex > 0);
    target->setCurrentIndex(privateIndex);
    send(a, QStringLiteral("私聊测试：仅双方可见"));
    QTRY_COMPARE(history(a).count(QStringLiteral("私聊测试：仅双方可见")), 1);
    QTRY_COMPARE(history(b).count(QStringLiteral("私聊测试：仅双方可见")), 1);
    target->setCurrentIndex(0);
    send(a, "public-after-private");
    QTRY_VERIFY(history(c).contains("public-after-private"));
    QVERIFY(!history(c).contains(QStringLiteral("私聊测试：仅双方可见")));
    qInfo("PASS: broadcast and private routing");

    // Exercise both incomplete and coalesced TCP frames with a raw peer.
    QTcpSocket raw;
    raw.connectToHost(QHostAddress::LocalHost, port);
    QTRY_COMPARE(raw.state(), QAbstractSocket::ConnectedState);
    const QByteArray login = Protocol::encode({{"type", "login"}, {"name", "Raw"}});
    raw.write(login.left(8));
    raw.flush();
    QTest::qWait(30);
    QCOMPARE(roster(a), all);
    raw.write(login.mid(8) + Protocol::encode({{"type", "chat"}, {"text", "framing-check"}}));
    QTRY_VERIFY(roster(a).contains("Raw"));
    for (ClientWindow *window : {&a, &b, &c})
        QTRY_COMPARE(history(*window).count("framing-check"), 1);
    raw.abort();
    QTRY_COMPARE(roster(a), all);
    QTRY_COMPARE(roster(b), all);
    QTRY_COMPARE(roster(c), all);
    QTRY_VERIFY(log->toPlainText().contains(QStringLiteral("Raw 连接中断")));
    qInfo("PASS: split/combined frames and abrupt peer disconnect");

    // Each real client sends a burst through its own network thread.
    for (int i = 0; i < 40; ++i) {
        send(a, QString("[A-%1]").arg(i));
        send(b, QString("[B-%1]").arg(i));
        send(c, QString("[C-%1]").arg(i));
    }
    const QRegularExpression burst(QStringLiteral("\\[[ABC]-[0-9]+\\]"));
    for (ClientWindow *window : {&a, &b, &c}) {
        QTRY_COMPARE(history(*window).count(burst), 120);
        const QString messages = history(*window);
        for (QChar prefix : {QChar('A'), QChar('B'), QChar('C')}) {
            qsizetype previous = -1;
            for (int i = 0; i < 40; ++i) {
                const QString token = QString("[%1-%2]").arg(prefix).arg(i);
                QCOMPARE(messages.count(token), 1);
                const qsizetype position = messages.indexOf(token);
                QVERIFY(position > previous);
                previous = position;
            }
        }
    }
    // Check the matching server-side route counts as well as each client transcript.
    QTRY_COMPARE(log->toPlainText().count(QStringLiteral("写入 3 个连接")), 122);
    qInfo("PASS: 120 rapid broadcasts, 360 deliveries, zero duplicates or gaps");

    target->setCurrentIndex(target->findData(QStringLiteral("小雨")));
    button(b, QStringLiteral("退出聊天室"))->click();
    QTRY_VERIFY(status(b).contains(QStringLiteral("已退出")));
    const QStringList remaining{"Alice", "Charlie"};
    QTRY_COMPARE(roster(a), remaining);
    QTRY_COMPARE(roster(c), remaining);
    QCOMPARE(target->currentIndex(), 0);
    QTRY_VERIFY(log->toPlainText().contains(QStringLiteral("小雨 主动退出")));
    qInfo("PASS: graceful exit, roster refresh, and stale recipient reset");

    const QString evidence = qEnvironmentVariable("CHAT_QA_OUTPUT");
    if (!evidence.isEmpty()) {
        QVERIFY(server.grab().save(evidence + "/server.png"));
        QVERIFY(a.grab().save(evidence + "/client.png"));
    }

    button(server, QStringLiteral("停止服务"))->click();
    QTRY_VERIFY(status(server).contains(QStringLiteral("服务已停止")));
    QTRY_VERIFY(status(a).contains(QStringLiteral("服务器已断开")));
    QTRY_VERIFY(status(c).contains(QStringLiteral("服务器已断开")));
    QCOMPARE(roster(a).size(), 0);
    QCOMPARE(roster(c).size(), 0);
    QTRY_VERIFY(log->toPlainText().contains(QStringLiteral("已关闭 2 个客户端连接")));

    button(server, QStringLiteral("启动服务"))->click();
    QTRY_VERIFY(status(server).contains(QStringLiteral("正在监听")));
    join(a, "Alice", port);
    QTRY_COMPARE(roster(a), QStringList{"Alice"});
    send(a, "reconnected");
    QTRY_COMPARE(history(a).count("reconnected"), 1);
    qInfo("PASS: listen failure, server shutdown, and reconnect");
}

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    Appearance::apply(app);
    ChatChecks checks;
    return QTest::qExec(&checks, argc, argv);
}

#include "chatchecks.moc"
