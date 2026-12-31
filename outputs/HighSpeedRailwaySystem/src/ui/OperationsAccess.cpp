// 登录窗口关闭即销毁密码输入框。后台窗口按次创建，关闭或切换数据目录后不保留授权。
#include "ui/PassengerWindow.h"
#include "ui/MainWindow.h"
#include "infrastructure/AdminAccount.h"
#include "ui/Theme.h"
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace rail::ui {
namespace {
bool authenticate(QWidget *parent, const AdminAccount &account)
{
    QDialog dialog(parent);
    dialog.setWindowTitle("经营动态");
    dialog.setObjectName("adminLogin");
    dialog.setFixedWidth(420);
    const bool setup = !account.exists();
    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(32,30,32,30);
    layout->setSpacing(14);
    layout->addWidget(theme::label(setup ? "设置本机管理员" : "管理员登录","heading"));
    layout->addWidget(theme::label(setup ? "首次使用，请为本机创建管理员账号。" : "登录后可以查看和管理全部票务数据。","secondary"));
    auto input = [layout](const QString &name, const QString &hint, bool secret) {
        auto *edit = new QLineEdit;
        edit->setObjectName(name);
        edit->setPlaceholderText(hint);
        edit->setAccessibleName(hint);
        edit->setMaxLength(secret ? 128 : 64);
        if (secret) edit->setEchoMode(QLineEdit::Password);
        edit->setProperty("role","ticketInput");
        layout->addWidget(edit);
        return edit;
    };
    auto *user = input("adminUser","管理员账号",false);
    auto *password = input("adminPassword", setup ? "密码，至少 8 位" : "密码",true);
    auto *confirm = setup ? input("confirmPassword","再次输入密码",true) : nullptr;
    auto *error = theme::label({},"pending");
    error->hide();
    layout->addWidget(error);
    auto *submit = new QPushButton(setup ? "创建并登录" : "登录");
    submit->setObjectName("adminSubmit");
    submit->setProperty("role","primary");
    submit->setDefault(true);
    layout->addWidget(submit);
    bool verified = false;
    QObject::connect(submit,&QPushButton::clicked,&dialog,[&] {
        if (setup && password->text()!=confirm->text()) {
            error->setText("两次输入的密码不一致");
            error->show();
            return;
        }
        const auto result = setup ? account.create(user->text(),password->text())
                                  : account.verify(user->text(),password->text());
        if (result.ok()) {
            verified = true;
            dialog.accept();
        } else {
            error->setText(result.message);
            error->show();
            password->selectAll();
            password->setFocus();
        }
    });
    return dialog.exec() == QDialog::Accepted && verified;
}
}

void PassengerWindow::openOperations()
{
    m_phone->clear();
    m_proof->clear();
    if (!authenticate(this,AdminAccount(m_accountFile))) return;
    QString directory;
    QDialog host(this);
    host.setObjectName("operationsSession");
    host.setWindowTitle("经营动态 · 管理员");
    auto *layout = new QVBoxLayout(&host);
    layout->setContentsMargins(0,0,0,0);
    auto *admin = new MainWindow(m_app,&host);
    admin->setWindowFlags(Qt::Widget);
    admin->useWorkspace(m_schedulePath,m_localPath,true);
    layout->addWidget(admin);
    connect(admin,&MainWindow::workspaceRequested,&host,[&](const QString &path){
        directory = path;
        host.accept();
    });
    connect(admin,&MainWindow::logoutRequested,&host,&QDialog::reject);
    host.resize(size());
    host.exec();
    if (!directory.isEmpty()) emit workspaceRequested(directory);
}
}
