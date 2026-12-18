#include "serverwindow.h"

#include "chatserver.h"
#include "protocol.h"

#include <QCloseEvent>
#include <QFont>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QTextBrowser>
#include <QTextCursor>
#include <QVBoxLayout>

ServerWindow::ServerWindow(QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle(QStringLiteral("聊天室服务器"));
    setObjectName(QStringLiteral("ServerWindow"));
    resize(802, 639);
    setMinimumSize(560, 420);

    m_server = new ChatServer(this);

    m_titleLabel = new QLabel(QStringLiteral("服务器日志："), this);
    m_titleLabel->setStyleSheet(QStringLiteral("QLabel { font-size: 10pt; }"));

    m_logView = new QTextBrowser(this);
    m_logView->setObjectName(QStringLiteral("logView"));
    m_logView->setReadOnly(true);
    m_logView->document()->setMaximumBlockCount(4000);
    m_logView->setFont(QFont(QStringLiteral("Consolas"), 9));
    m_logView->setStyleSheet(QStringLiteral(
        "QTextBrowser#logView { border: 1px solid #c0c0c0; background-color: #ffffff; }"));

    m_toggleButton = new QPushButton(QStringLiteral("启动服务器"), this);
    m_toggleButton->setFixedWidth(110);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 10, 12, 10);
    layout->setSpacing(8);
    layout->addWidget(m_titleLabel);
    layout->addWidget(m_logView, 1);

    auto *bottom = new QHBoxLayout;
    bottom->addStretch(1);
    bottom->addWidget(m_toggleButton);
    layout->addLayout(bottom);

    setStyleSheet(QStringLiteral("QWidget#ServerWindow { background-color: #ffffff; }"));

    connect(m_toggleButton, &QPushButton::clicked, this, &ServerWindow::onToggleClicked);
    connect(m_server, &ChatServer::logMessage, this, &ServerWindow::appendLog);
    connect(m_server, &ChatServer::runningChanged, this, &ServerWindow::onStateChanged);
}

ServerWindow::~ServerWindow()
{
    if (m_server && m_server->isRunning())
        m_server->stopServer();
}

void ServerWindow::setPort(quint16 port)
{
    m_port = port;
}

void ServerWindow::setLogFilePath(const QString &path)
{
    m_server->setLogFilePath(path);
}

void ServerWindow::autoStart()
{
    if (!m_server->isRunning())
        onToggleClicked();
}

void ServerWindow::onToggleClicked()
{
    if (m_server->isRunning()) {
        m_server->stopServer();
        return;
    }

    if (!m_server->startServer(m_port)) {
        QMessageBox::warning(this, QStringLiteral("启动失败"),
                             QStringLiteral("服务器端口 %1 启动失败：%2")
                                 .arg(m_port)
                                 .arg(m_server->lastError()));
    }
}

void ServerWindow::appendLog(const QString &line)
{
    QTextCursor cursor(m_logView->document());
    cursor.movePosition(QTextCursor::End);
    cursor.insertText(line);
    cursor.insertText(QStringLiteral("\n"));
    m_logView->setTextCursor(cursor);
    m_logView->ensureCursorVisible();
}

void ServerWindow::onStateChanged(bool running)
{
    m_toggleButton->setText(running ? QStringLiteral("停止服务器") : QStringLiteral("启动服务器"));
}

void ServerWindow::closeEvent(QCloseEvent *event)
{
    if (m_server && m_server->isRunning())
        m_server->stopServer();
    event->accept();
}
