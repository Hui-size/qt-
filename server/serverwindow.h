#pragma once

#include <QThread>
#include <QWidget>

class ServerWorker;

class ServerWindow : public QWidget
{
    Q_OBJECT

public:
    ServerWindow();
    ~ServerWindow() override;

signals:
    void startRequested(const QString &address, quint16 port);
    void stopRequested();

private:
    QThread m_thread;
    ServerWorker *m_worker;
};
