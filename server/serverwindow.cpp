#include "serverwindow.h"
#include "serverworker.h"
#include "../common/appearance.h"
#include "../common/protocol.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

ServerWindow::ServerWindow()
    : m_worker(new ServerWorker)
{
    setObjectName("window");
    setWindowTitle(tr("多线程聊天室 · 服务端"));
    resize(730, 520);
    setMinimumSize(550, 360);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(18, 18, 18, 18);
    layout->setSpacing(12);

    auto *banner = new QFrame;
    banner->setObjectName("banner");
    auto *bannerLayout = new QHBoxLayout(banner);
    bannerLayout->setContentsMargins(16, 12, 16, 12);
    bannerLayout->addWidget(Appearance::label(tr("聊天室服务端"), "title"), 1);
    auto *online = Appearance::label(tr("在线 0 人"), "badge");
    online->setAccessibleName(tr("在线人数"));
    bannerLayout->addWidget(online);
    layout->addWidget(banner);

    auto *controls = new QHBoxLayout;
    auto *address = new QLineEdit("127.0.0.1");
    address->setAccessibleName(tr("监听地址"));
    address->setToolTip(tr("本机演示使用 127.0.0.1，监听全部 IPv4 网卡可输入 0.0.0.0。"));
    auto *port = new QSpinBox;
    port->setAccessibleName(tr("监听端口"));
    port->setRange(1, 65535);
    port->setValue(Protocol::DefaultPort);
    auto *toggle = new QPushButton(tr("启动服务"));
    toggle->setObjectName("primary");
    controls->addWidget(new QLabel(tr("监听地址")));
    controls->addWidget(address, 1);
    controls->addWidget(new QLabel(tr("端口")));
    controls->addWidget(port);
    controls->addWidget(toggle);
    layout->addLayout(controls);

    auto *status = Appearance::label(tr("等待启动"), "status");
    status->setWordWrap(true);
    layout->addWidget(status);

    auto *logHeader = new QHBoxLayout;
    logHeader->addWidget(Appearance::label(tr("运行日志"), "section"), 1);
    auto *clear = new QPushButton(tr("清空日志"));
    logHeader->addWidget(clear);
    layout->addLayout(logHeader);

    auto *log = new QPlainTextEdit;
    log->setObjectName("serverLog");
    log->setAccessibleName(tr("运行日志"));
    log->setReadOnly(true);
    log->setMaximumBlockCount(3000);
    log->setFont(QFont("Consolas", 10));
    log->setPlaceholderText(tr("这里显示监听、连接、成员变化及消息路由。"));
    layout->addWidget(log, 1);
    connect(clear, &QPushButton::clicked, log, &QPlainTextEdit::clear);

    m_worker->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_worker, &QObject::deleteLater);
    connect(this, &ServerWindow::startRequested, m_worker, &ServerWorker::start);
    connect(this, &ServerWindow::stopRequested, m_worker, &ServerWorker::stop);
    connect(m_worker, &ServerWorker::logAdded, log, &QPlainTextEdit::appendPlainText);
    connect(m_worker, &ServerWorker::onlineChanged, this, [online](int count) {
        online->setText(tr("在线 %1 人").arg(count));
    });

    connect(toggle, &QPushButton::clicked, this, [this, toggle, address, port, status] {
        toggle->setEnabled(false);
        if (address->isEnabled()) {
            status->setText(tr("正在启动…"));
            emit startRequested(address->text().trimmed(), static_cast<quint16>(port->value()));
        } else {
            status->setText(tr("正在停止…"));
            emit stopRequested();
        }
    });
    connect(m_worker, &ServerWorker::listeningChanged, this,
            [toggle, address, port, status](bool listening, const QString &text) {
        status->setText(text);
        toggle->setText(listening ? tr("停止服务") : tr("启动服务"));
        address->setEnabled(!listening);
        port->setEnabled(!listening);
        toggle->setEnabled(true);
    });
    m_thread.start();
}

ServerWindow::~ServerWindow()
{
    QMetaObject::invokeMethod(m_worker, &ServerWorker::stop, Qt::BlockingQueuedConnection);
    m_thread.quit();
    m_thread.wait();
}
