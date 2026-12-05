#pragma once

#include "clientthread.h"
#include <QWidget>

class QLabel;
class QLineEdit;
class QSpinBox;
class QPushButton;
class QPlainTextEdit;
class QListWidget;
class QComboBox;

class ClientWindow : public QWidget
{
    Q_OBJECT

public:
    ClientWindow();
    ~ClientWindow() override;

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    enum class State { Starting, Offline, Joining, Online, Leaving };

    void changeState(State state, const QString &status);
    void updateUsers(const QStringList &users);
    void toggleConnection();
    void sendMessage();
    void updateSendButton();

    ClientThread m_thread;
    State m_state = State::Starting;
    bool m_closeRequested = false;
    QString m_name;

    QLabel *m_badge;
    QLabel *m_status;
    QLabel *m_rosterTitle;
    QLineEdit *m_host;
    QSpinBox *m_port;
    QLineEdit *m_nickname;
    QPushButton *m_join;
    QPlainTextEdit *m_history;
    QListWidget *m_roster;
    QComboBox *m_target;
    QLineEdit *m_message;
    QPushButton *m_send;
};
