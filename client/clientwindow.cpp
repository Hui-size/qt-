#include "clientwindow.h"
#include "../common/appearance.h"
#include "../common/protocol.h"

#include <QCloseEvent>
#include <QComboBox>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTimer>
#include <QVBoxLayout>

ClientWindow::ClientWindow()
{
    setObjectName("window");
    setWindowTitle(tr("多线程聊天室 · 客户端"));
    resize(770, 555);
    setMinimumSize(635, 410);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(18, 18, 18, 18);
    layout->setSpacing(12);

    auto *banner = new QFrame;
    banner->setObjectName("banner");
    auto *bannerLayout = new QHBoxLayout(banner);
    bannerLayout->setContentsMargins(16, 12, 16, 12);
    bannerLayout->addWidget(Appearance::label(tr("多线程聊天室"), "title"), 1);
    m_badge = Appearance::label(tr("未连接"), "badge");
    bannerLayout->addWidget(m_badge);
    layout->addWidget(banner);

    auto *connection = new QHBoxLayout;
    m_host = new QLineEdit("127.0.0.1");
    m_host->setObjectName("host");
    m_host->setAccessibleName(tr("服务器地址"));
    m_port = new QSpinBox;
    m_port->setObjectName("port");
    m_port->setAccessibleName(tr("服务器端口"));
    m_port->setRange(1, 65535);
    m_port->setValue(Protocol::DefaultPort);
    m_nickname = new QLineEdit;
    m_nickname->setObjectName("nickname");
    m_nickname->setAccessibleName(tr("昵称"));
    m_nickname->setPlaceholderText(tr("输入昵称"));
    m_nickname->setMaxLength(Protocol::NameLimit);
    m_join = new QPushButton(tr("加入聊天室"));
    m_join->setObjectName("primary");
    connection->addWidget(new QLabel(tr("服务器")));
    connection->addWidget(m_host, 2);
    connection->addWidget(new QLabel(tr("端口")));
    connection->addWidget(m_port);
    connection->addWidget(new QLabel(tr("昵称")));
    connection->addWidget(m_nickname, 1);
    connection->addWidget(m_join);
    layout->addLayout(connection);

    m_status = Appearance::label(QString(), "status");
    m_status->setWordWrap(true);
    layout->addWidget(m_status);

    auto *content = new QGridLayout;
    content->setHorizontalSpacing(12);
    content->addWidget(Appearance::label(tr("消息"), "section"), 0, 0);
    m_rosterTitle = Appearance::label(tr("在线成员（0）"), "section");
    content->addWidget(m_rosterTitle, 0, 1);
    m_history = new QPlainTextEdit;
    m_history->setObjectName("history");
    m_history->setAccessibleName(tr("聊天消息"));
    m_history->setReadOnly(true);
    m_history->setMaximumBlockCount(2000);
    m_history->setPlaceholderText(tr("加入聊天室后，收到的消息将在这里显示。"));
    content->addWidget(m_history, 1, 0);
    m_roster = new QListWidget;
    m_roster->setObjectName("roster");
    m_roster->setAccessibleName(tr("在线成员"));
    m_roster->setToolTip(tr("双击其他成员，选择对方作为私聊对象。"));
    m_roster->setMinimumWidth(152);
    m_roster->setMaximumWidth(220);
    content->addWidget(m_roster, 1, 1);
    content->setColumnStretch(0, 1);
    layout->addLayout(content, 1);

    auto *composer = new QHBoxLayout;
    m_target = new QComboBox;
    m_target->setObjectName("target");
    m_target->setAccessibleName(tr("收件对象"));
    m_target->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_target->setMinimumContentsLength(10);
    m_message = new QLineEdit;
    m_message->setObjectName("messageInput");
    m_message->setAccessibleName(tr("消息内容"));
    m_message->setPlaceholderText(tr("输入消息，按 Enter 发送"));
    m_message->setMaxLength(Protocol::MessageLimit);
    m_send = new QPushButton(tr("发送"));
    m_send->setObjectName("primary");
    composer->addWidget(new QLabel(tr("发送给")));
    composer->addWidget(m_target);
    composer->addWidget(m_message, 1);
    composer->addWidget(m_send);
    layout->addLayout(composer);

    connect(m_join, &QPushButton::clicked, this, &ClientWindow::toggleConnection);
    connect(m_nickname, &QLineEdit::returnPressed, this, [this] {
        if (m_state == State::Offline)
            toggleConnection();
    });
    connect(m_send, &QPushButton::clicked, this, &ClientWindow::sendMessage);
    connect(m_message, &QLineEdit::returnPressed, this, &ClientWindow::sendMessage);
    connect(m_message, &QLineEdit::textChanged, this, &ClientWindow::updateSendButton);
    connect(m_roster, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) {
        const int index = m_target->findData(item->data(Qt::UserRole));
        if (index > 0)
            m_target->setCurrentIndex(index);
    });

    connect(&m_thread, &ClientThread::ready, this, [this] {
        changeState(State::Offline, tr("输入服务器地址和昵称后加入。"));
    });
    connect(&m_thread, &ClientThread::welcomed, this, [this](const QString &name) {
        if (m_state != State::Joining)
            return;
        m_name = name;
        m_history->clear();
        changeState(State::Online, tr("已加入 %1:%2，昵称 %3。")
                                        .arg(m_host->text().trimmed()).arg(m_port->value()).arg(name));
        m_message->setFocus();
    });
    connect(&m_thread, &ClientThread::offline, this, [this](const QString &reason) {
        m_name.clear();
        updateUsers({});
        changeState(State::Offline, reason);
        if (m_closeRequested)
            QTimer::singleShot(0, this, &QWidget::close);
    });
    connect(&m_thread, &ClientThread::usersChanged, this, [this](const QStringList &users) {
        if (m_state == State::Online)
            updateUsers(users);
    });
    connect(&m_thread, &ClientThread::messageReceived, this,
            [this](const QString &time, const QString &sender, const QString &target, const QString &text) {
        const QString route = target.isEmpty() ? tr("%1 · 广播").arg(sender)
                                              : tr("%1 → %2 · 私聊").arg(sender, target);
        m_history->appendPlainText(QStringLiteral("[%1] %2\n%3").arg(time, route, text));
    });
    connect(&m_thread, &ClientThread::noticeReceived, this, [this](const QString &reason) {
        m_history->appendPlainText(tr("系统消息 · %1").arg(reason));
    });

    updateUsers({});
    changeState(State::Starting, tr("正在初始化网络线程…"));
    m_thread.start();
}

ClientWindow::~ClientWindow()
{
    m_thread.requestInterruption();
    m_thread.quit();
    m_thread.wait();
}

void ClientWindow::closeEvent(QCloseEvent *event)
{
    if (m_state == State::Online || m_state == State::Joining)
        toggleConnection();
    if (m_state == State::Leaving) {
        m_closeRequested = true;
        event->ignore();
        return;
    }
    event->accept();
}

void ClientWindow::changeState(State state, const QString &status)
{
    m_state = state;
    const bool offline = state == State::Offline;
    const bool online = state == State::Online;

    m_host->setEnabled(offline);
    m_port->setEnabled(offline);
    m_nickname->setEnabled(offline);
    m_target->setEnabled(online);
    m_message->setEnabled(online);
    m_join->setEnabled(offline || online || state == State::Joining);

    switch (state) {
    case State::Starting:
    case State::Offline:
        m_badge->setText(tr("未连接"));
        m_join->setText(tr("加入聊天室"));
        break;
    case State::Joining:
        m_badge->setText(tr("正在连接"));
        m_join->setText(tr("取消连接"));
        break;
    case State::Online:
        m_badge->setText(tr("已连接"));
        m_join->setText(tr("退出聊天室"));
        break;
    case State::Leaving:
        m_badge->setText(tr("正在断开"));
        m_join->setText(tr("正在断开…"));
        break;
    }
    m_status->setText(status);
    updateSendButton();
}

void ClientWindow::updateUsers(const QStringList &users)
{
    const QString selected = m_target->currentData().toString();
    const QSignalBlocker blocker(m_target);
    m_target->clear();
    m_target->addItem(tr("所有成员"), QString());
    m_roster->clear();
    for (const QString &name : users) {
        auto *item = new QListWidgetItem(name == m_name ? tr("%1（我）").arg(name) : name, m_roster);
        item->setData(Qt::UserRole, name);
        if (name != m_name)
            m_target->addItem(name, name);
    }
    m_target->setCurrentIndex(qMax(0, m_target->findData(selected)));
    m_rosterTitle->setText(tr("在线成员（%1）").arg(users.size()));
}

void ClientWindow::toggleConnection()
{
    if (m_state == State::Online || m_state == State::Joining) {
        changeState(State::Leaving, tr("正在断开连接…"));
        emit m_thread.leaveRequested();
        return;
    }
    if (m_state != State::Offline)
        return;

    const QString host = m_host->text().trimmed();
    const QString name = m_nickname->text().trimmed();
    if (host.isEmpty() || name.isEmpty()) {
        m_status->setText(tr("请填写服务器地址和昵称。"));
        (host.isEmpty() ? m_host : m_nickname)->setFocus();
        return;
    }

    changeState(State::Joining, tr("正在连接 %1:%2…").arg(host).arg(m_port->value()));
    emit m_thread.joinRequested(host, static_cast<quint16>(m_port->value()), name);
}

void ClientWindow::sendMessage()
{
    const QString text = m_message->text().trimmed();
    if (m_state != State::Online || text.isEmpty())
        return;
    emit m_thread.chatRequested(text, m_target->currentData().toString());
    m_message->clear();
    m_message->setFocus();
}

void ClientWindow::updateSendButton()
{
    m_send->setEnabled(m_state == State::Online && !m_message->text().trimmed().isEmpty());
}
