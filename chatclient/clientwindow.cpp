#include "clientwindow.h"

#include "chatclient.h"
#include "protocol.h"

#include <QComboBox>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QTextBrowser>
#include <QTextCursor>
#include <QTimer>
#include <QVBoxLayout>

ClientWindow::ClientWindow(const QString &host, quint16 port, const QString &nick,
                           bool autoLogin, const QString &autoSay, const QString &autoTarget,
                           QWidget *parent)
    : QWidget(parent)
    , m_port(port)
    , m_autoSay(autoSay)
    , m_autoTarget(autoTarget)
    , m_autoLogin(autoLogin)
{
    buildUi();

    m_leHost->setText(host);
    m_leNick->setText(nick);
    if (m_autoLogin) {
        QTimer::singleShot(600, this, [this]() { attemptLogin(); });
    }
}

ClientWindow::~ClientWindow() = default;

void ClientWindow::buildUi()
{
    setWindowTitle(QStringLiteral("聊天室客户端"));
    setObjectName(QStringLiteral("ClientWindow"));
    resize(802, 639);
    setMinimumSize(560, 420);

    m_client = new ChatClient(this);

    m_bannerLabel = new QLabel(QStringLiteral("李佳浩的聊天室（2022414120112）"), this);
    m_bannerLabel->setObjectName(QStringLiteral("bannerLabel"));
    m_bannerLabel->setFixedHeight(56);
    m_bannerLabel->setAlignment(Qt::AlignVCenter | Qt::AlignLeft);

    // ---------------- 登录页 ----------------
    m_loginPage = new QWidget(this);
    auto *loginRoot = new QVBoxLayout(m_loginPage);
    loginRoot->setContentsMargins(0, 0, 0, 0);
    loginRoot->setSpacing(0);

    auto *card = new QFrame(m_loginPage);
    card->setObjectName(QStringLiteral("loginCard"));
    card->setFixedSize(302, 150);

    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(18, 14, 18, 12);
    cardLayout->setSpacing(8);

    auto *form = new QGridLayout;
    form->setContentsMargins(0, 0, 0, 0);
    form->setHorizontalSpacing(8);
    form->setVerticalSpacing(8);

    auto *labHost = new QLabel(QStringLiteral("服务器IP地址："), card);
    m_leHost = new QLineEdit(card);
    m_leHost->setText(QStringLiteral("127.0.0.1"));
    m_leHost->setMinimumWidth(150);

    auto *labNick = new QLabel(QStringLiteral("昵称："), card);
    m_leNick = new QLineEdit(card);
    m_leNick->setMinimumWidth(150);

    form->addWidget(labHost, 0, 0);
    form->addWidget(m_leHost, 0, 1);
    form->addWidget(labNick, 1, 0);
    form->addWidget(m_leNick, 1, 1);
    cardLayout->addLayout(form);

    auto *buttonRow = new QHBoxLayout;
    buttonRow->addStretch(1);
    m_btnLogin = new QPushButton(QStringLiteral("登录聊天室"), card);
    m_btnLogin->setFixedWidth(90);
    buttonRow->addWidget(m_btnLogin);
    buttonRow->addStretch(1);
    cardLayout->addLayout(buttonRow);

    auto *cardRow = new QHBoxLayout;
    cardRow->addStretch(1);
    cardRow->addWidget(card);
    cardRow->addStretch(1);

    m_labStatus = new QLabel(m_loginPage);
    m_labStatus->setAlignment(Qt::AlignCenter);
    m_labStatus->setWordWrap(true);
    m_labStatus->setMinimumHeight(22);
    m_labStatus->hide();

    loginRoot->addStretch(1);
    loginRoot->addLayout(cardRow);
    loginRoot->addSpacing(6);
    loginRoot->addWidget(m_labStatus);
    loginRoot->addStretch(1);

    // ---------------- 聊天页 ----------------
    m_chatPage = new QWidget(this);
    auto *chatLayout = new QVBoxLayout(m_chatPage);
    chatLayout->setContentsMargins(10, 10, 10, 10);
    chatLayout->setSpacing(8);

    auto *contentRow = new QHBoxLayout;
    contentRow->setContentsMargins(0, 0, 0, 0);
    contentRow->setSpacing(10);

    m_chatView = new QTextBrowser(m_chatPage);
    m_chatView->setObjectName(QStringLiteral("chatView"));
    m_chatView->setOpenLinks(false);
    m_chatView->setFocusPolicy(Qt::ClickFocus);

    m_userList = new QListWidget(m_chatPage);
    m_userList->setObjectName(QStringLiteral("userList"));
    m_userList->setFixedWidth(130);
    m_userList->setFocusPolicy(Qt::NoFocus);

    contentRow->addWidget(m_chatView, 1);
    contentRow->addWidget(m_userList);
    chatLayout->addLayout(contentRow, 1);

    auto *inputRow = new QHBoxLayout;
    inputRow->setContentsMargins(0, 0, 0, 0);
    inputRow->setSpacing(8);

    m_targetCombo = new QComboBox(m_chatPage);
    m_targetCombo->setFixedWidth(100);
    m_targetCombo->addItem(QStringLiteral("所有人"));
    m_targetCombo->setToolTip(QStringLiteral("选择发送对象：所有人或某个在线用户"));

    m_leInput = new QLineEdit(m_chatPage);

    m_btnSend = new QPushButton(QStringLiteral("发送"), m_chatPage);
    m_btnSend->setFixedWidth(80);

    m_btnQuit = new QPushButton(QStringLiteral("退出"), m_chatPage);
    m_btnQuit->setFixedWidth(80);

    inputRow->addWidget(m_targetCombo);
    inputRow->addWidget(m_leInput, 1);
    inputRow->addWidget(m_btnSend);
    inputRow->addWidget(m_btnQuit);
    chatLayout->addLayout(inputRow);

    m_stack = new QStackedWidget(this);
    m_stack->addWidget(m_loginPage);
    m_stack->addWidget(m_chatPage);
    m_stack->setCurrentWidget(m_loginPage);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    root->addWidget(m_bannerLabel);
    root->addWidget(m_stack, 1);

    setStyleSheet(QStringLiteral(
        "QWidget#ClientWindow { background-color: #ffffff; }"
        "QLabel#bannerLabel { background-color: #009688; color: #ffffff; "
        "font-family: \"Microsoft YaHei\"; font-size: 21pt; padding-left: 20px; }"
        "QFrame#loginCard { background-color: #ffffff; border: 1px solid #bdbdbd; "
        "border-radius: 12px; }"
        "QFrame#loginCard QLabel { font-size: 10pt; }"
        "QFrame#loginCard QLineEdit { font-size: 10pt; }"
        "QFrame#loginCard QPushButton { font-size: 10pt; }"
        "QTextBrowser#chatView, QListWidget#userList { border: 1px solid #c0c0c0; "
        "background-color: #ffffff; font-size: 10pt; }"));

    setChatEnabled(false);

    connect(m_btnLogin, &QPushButton::clicked, this, &ClientWindow::attemptLogin);
    connect(m_leHost, &QLineEdit::returnPressed, this, &ClientWindow::attemptLogin);
    connect(m_leNick, &QLineEdit::returnPressed, this, &ClientWindow::attemptLogin);
    connect(m_btnSend, &QPushButton::clicked, this, &ClientWindow::onSendClicked);
    connect(m_leInput, &QLineEdit::returnPressed, this, &ClientWindow::onSendClicked);
    connect(m_btnQuit, &QPushButton::clicked, this, &ClientWindow::onQuitClicked);

    connect(m_client, &ChatClient::loginSucceeded, this, &ClientWindow::onLoginSucceeded);
    connect(m_client, &ChatClient::loginFailed, this, &ClientWindow::onLoginFailed);
    connect(m_client, &ChatClient::connectionFailed, this, &ClientWindow::onConnectionFailed);
    connect(m_client, &ChatClient::connectionLost, this, &ClientWindow::onConnectionLost);
    connect(m_client, &ChatClient::left, this, &ClientWindow::onLeft);
    connect(m_client, &ChatClient::userListChanged, this, &ClientWindow::onUserListChanged);
    connect(m_client, &ChatClient::messageReceived, this, &ClientWindow::onMessageReceived);
    connect(m_client, &ChatClient::privateMessageReceived, this, &ClientWindow::onPrivateMessageReceived);
    connect(m_client, &ChatClient::serverError, this, &ClientWindow::onServerError);
}

void ClientWindow::attemptLogin()
{
    if (!m_btnLogin->isEnabled())
        return;

    const QString host = m_leHost->text().trimmed();
    const QString nick = m_leNick->text().trimmed();
    if (host.isEmpty()) {
        showStatus(QStringLiteral("请输入服务器 IP 地址"), true);
        m_leHost->setFocus();
        return;
    }
    if (!ChatProtocol::isValidNickname(nick)) {
        showStatus(QStringLiteral("昵称不能为空、不能含空白字符，且不超过 20 个字符"), true);
        m_leNick->setFocus();
        return;
    }

    m_activeNick = nick;
    m_btnLogin->setEnabled(false);
    showStatus(QStringLiteral("正在连接服务器..."), false);
    m_client->login(host, m_port, nick);
}

void ClientWindow::onSendClicked()
{
    if (!m_client->isLoggedIn())
        return;
    const QString text = m_leInput->text().trimmed();
    if (text.isEmpty()) {
        m_leInput->setFocus();
        return;
    }

    const QString target = m_targetCombo->currentText();
    if (target.isEmpty() || target == QStringLiteral("所有人"))
        m_client->sendMessage(text);
    else
        m_client->sendPrivate(target, text);

    m_leInput->clear();
    m_leInput->setFocus();
}

void ClientWindow::onQuitClicked()
{
    if (!m_client->isLoggedIn())
        return;
    setChatEnabled(false);
    m_client->leave();
}

void ClientWindow::onLoginSucceeded(const QStringList &users)
{
    m_btnLogin->setEnabled(true);
    m_stack->setCurrentWidget(m_chatPage);
    m_chatView->clear();
    m_labStatus->clear();
    m_labStatus->hide();
    refreshUsers(users);
    setChatEnabled(true);
    m_leInput->clear();
    m_leInput->setFocus();

    if (!m_autoSay.isEmpty()) {
        // 辅助调试/截图：登录 4 秒后自动发送一条预先指定的消息
        const QString text = m_autoSay;
        const QString target = m_autoTarget;
        QTimer::singleShot(4000, this, [this, text, target]() {
            if (!m_client->isLoggedIn())
                return;
            if (target.isEmpty())
                m_client->sendMessage(text);
            else
                m_client->sendPrivate(target, text);
        });
    }
}

void ClientWindow::onLoginFailed(const QString &reason)
{
    m_btnLogin->setEnabled(true);
    m_stack->setCurrentWidget(m_loginPage);
    showStatus(reason, true);
    if (reason.contains(QStringLiteral("昵称")))
        m_leNick->setFocus();
    else
        m_leHost->setFocus();
}

void ClientWindow::onConnectionFailed(const QString &reason)
{
    m_btnLogin->setEnabled(true);
    m_stack->setCurrentWidget(m_loginPage);
    showStatus(QStringLiteral("连接服务器失败：%1").arg(reason), true);
    m_leHost->setFocus();
}

void ClientWindow::onConnectionLost(const QString &reason)
{
    setChatEnabled(false);
    m_btnLogin->setEnabled(true);
    m_stack->setCurrentWidget(m_loginPage);
    showStatus(reason, true);
    m_leHost->setFocus();
}

void ClientWindow::onLeft()
{
    setChatEnabled(false);
    m_btnLogin->setEnabled(true);
    m_stack->setCurrentWidget(m_loginPage);
    showStatus(QStringLiteral("已退出聊天室"), false);
    m_leHost->setFocus();
}

void ClientWindow::onUserListChanged(const QStringList &users)
{
    refreshUsers(users);
}

void ClientWindow::onMessageReceived(const QString &sender, const QString &text)
{
    appendChat(QStringLiteral("%1 : %2").arg(sender, text));
}

void ClientWindow::onPrivateMessageReceived(const QString &sender, const QString &receiver,
                                            const QString &text)
{
    QString line;
    if (sender == m_activeNick)
        line = QStringLiteral("我 -> %1（私聊）：%2").arg(receiver, text);
    else
        line = QStringLiteral("%1 -> 我（私聊）：%2").arg(sender, text);
    appendChat(line);
}

void ClientWindow::onServerError(const QString &message)
{
    appendChat(QStringLiteral("[错误] %1").arg(message));
}

void ClientWindow::refreshUsers(const QStringList &users)
{
    m_userList->clear();
    for (const QString &name : users)
        m_userList->addItem(name == m_activeNick ? name + QLatin1Char('*') : name);

    // 重建“发送给”下拉框，尽量保持之前选中的私聊对象
    const QString current = m_targetCombo->currentText();
    QSignalBlocker blocker(m_targetCombo);
    m_targetCombo->clear();
    m_targetCombo->addItem(QStringLiteral("所有人"));
    for (const QString &name : users) {
        if (name != m_activeNick)
            m_targetCombo->addItem(name);
    }
    const int index = m_targetCombo->findText(current);
    if (index >= 0)
        m_targetCombo->setCurrentIndex(index);
}

void ClientWindow::appendChat(const QString &line)
{
    QTextCursor cursor(m_chatView->document());
    cursor.movePosition(QTextCursor::End);
    if (!m_chatView->document()->isEmpty())
        cursor.insertText(QStringLiteral("\n"));
    cursor.insertText(line);
    m_chatView->setTextCursor(cursor);
    m_chatView->ensureCursorVisible();
}

void ClientWindow::showStatus(const QString &text, bool isError)
{
    m_labStatus->setStyleSheet(isError
                                   ? QStringLiteral("QLabel { color: #c62828; font-size: 9pt; }")
                                   : QStringLiteral("QLabel { color: #666666; font-size: 9pt; }"));
    m_labStatus->setText(text);
    m_labStatus->setVisible(!text.isEmpty());
}

void ClientWindow::setChatEnabled(bool enabled)
{
    m_btnSend->setEnabled(enabled);
    m_btnQuit->setEnabled(enabled);
    m_leInput->setEnabled(enabled);
    m_targetCombo->setEnabled(enabled);
}
