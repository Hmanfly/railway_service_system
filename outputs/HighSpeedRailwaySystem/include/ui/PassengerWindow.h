// 旅客窗口只持有当前查询条件。管理员工作区仅在本次认证成功后创建。
#pragma once
#include <QMainWindow>

namespace rail { class ApplicationController; }
class QLineEdit;
class QStackedWidget;
class QPushButton;
class QPropertyAnimation;
namespace rail::ui {
class TicketPage;
class PassengerWindow final : public QMainWindow {
    Q_OBJECT
public:
    PassengerWindow(ApplicationController &app, const QString &accountFile,
                    const QString &schedulePath, const QString &localPath);
signals:
    void workspaceRequested(const QString &directory);
private:
    QWidget *orderLookup();
    void selectPage(QPushButton *entry);
    void updateNavigation(bool animate);
    void showEvent(QShowEvent *event) override;
    void openOperations();
    ApplicationController &m_app;
    const QString m_accountFile, m_schedulePath, m_localPath;
    QStackedWidget *m_pages;
    TicketPage *m_tickets;
    QPushButton *m_home, *m_search, *m_orders;
    QWidget *m_marker;
    QPropertyAnimation *m_glide;
    QLineEdit *m_phone, *m_proof;
};
}
