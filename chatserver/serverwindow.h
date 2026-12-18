#ifndef SERVERWINDOW_H
#define SERVERWINDOW_H

#include <QWidget>

class ChatServer;
class QLabel;
class QPushButton;
class QTextBrowser;

class ServerWindow : public QWidget
{
    Q_OBJECT
public:
    explicit ServerWindow(QWidget *parent = nullptr);
    ~ServerWindow() override;

    void setPort(quint16 port);
    void setLogFilePath(const QString &path);
    void autoStart();

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void onToggleClicked();
    void appendLog(const QString &line);
    void onStateChanged(bool running);

private:
    ChatServer *m_server = nullptr;
    QLabel *m_titleLabel = nullptr;
    QTextBrowser *m_logView = nullptr;
    QPushButton *m_toggleButton = nullptr;
    quint16 m_port = 1234;
};

#endif // SERVERWINDOW_H
