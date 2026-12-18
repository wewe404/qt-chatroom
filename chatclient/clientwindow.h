#ifndef CLIENTWINDOW_H
#define CLIENTWINDOW_H

#include <QStringList>
#include <QWidget>

class ChatClient;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QStackedWidget;
class QTextBrowser;

class ClientWindow : public QWidget
{
    Q_OBJECT
public:
    explicit ClientWindow(const QString &host, quint16 port, const QString &nick,
                          bool autoLogin, const QString &autoSay, const QString &autoTarget,
                          QWidget *parent = nullptr);
    ~ClientWindow() override;

private slots:
    void attemptLogin();
    void onSendClicked();
    void onQuitClicked();
    void onLoginSucceeded(const QStringList &users);
    void onLoginFailed(const QString &reason);
    void onConnectionFailed(const QString &reason);
    void onConnectionLost(const QString &reason);
    void onLeft();
    void onUserListChanged(const QStringList &users);
    void onMessageReceived(const QString &sender, const QString &text);
    void onPrivateMessageReceived(const QString &sender, const QString &receiver, const QString &text);
    void onServerError(const QString &message);

private:
    void buildUi();
    void refreshUsers(const QStringList &users);
    void appendChat(const QString &line);
    void showStatus(const QString &text, bool isError);
    void setChatEnabled(bool enabled);

    ChatClient *m_client = nullptr;
    QLabel *m_bannerLabel = nullptr;
    QStackedWidget *m_stack = nullptr;
    QWidget *m_loginPage = nullptr;
    QWidget *m_chatPage = nullptr;

    QLineEdit *m_leHost = nullptr;
    QLineEdit *m_leNick = nullptr;
    QPushButton *m_btnLogin = nullptr;
    QLabel *m_labStatus = nullptr;

    QTextBrowser *m_chatView = nullptr;
    QListWidget *m_userList = nullptr;
    QComboBox *m_targetCombo = nullptr;
    QLineEdit *m_leInput = nullptr;
    QPushButton *m_btnSend = nullptr;
    QPushButton *m_btnQuit = nullptr;

    quint16 m_port = 1234;
    QString m_activeNick;
    QString m_autoSay;
    QString m_autoTarget;
    bool m_autoLogin = false;
};

#endif // CLIENTWINDOW_H
