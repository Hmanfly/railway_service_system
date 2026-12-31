// 桌面主框架负责组合页面、导航和状态区，不持有业务数据。
#pragma once

#include "ui/dialogs/SettingsDialog.h"

#include <QMainWindow>
#include "services/TrainSearchTypes.h"
#include <optional>
class QStackedWidget;

class QLabel;
class QPushButton;

namespace rail { class ApplicationController; }

namespace rail::ui {

class Sidebar;

class MainWindow final : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    explicit MainWindow(ApplicationController &controller, QWidget *parent = nullptr);

    // 将独立工具窗口嵌入桌面工作区，保留原有独立对话框调用接口。
    void useWorkspace(const QString &practicePath, const QString &localPath, bool admin = false);
signals:
    void logoutRequested();
    void workspaceRequested(const QString &directory);
private:
    void navigate(const QString &id, std::optional<TrainSearchQuery> initial = {});
    void showPage(QDialog *page, const QString &id);
    void setupQuickSearch();
    void setupWorkspaceMenu(const QString &practicePath, const QString &localPath);
    void extendSchedule();
    void resizeEvent(QResizeEvent *event) override;
    void adaptWorkspace();
    bool m_small = false;
    bool m_admin = false;
    bool m_embedded = false;
    QStackedWidget *m_pages;
    QLabel *m_heading;
    QWidget *createHeader();
    QWidget *createFooter();
    void updateClock();
    void showSettings();
    void showInformation();
    void refreshStatus();
    void showDemo();

    Sidebar *m_sidebar;
    QPushButton *m_toggle;
    QPushButton *m_demo;
    QLabel *m_date;
    QLabel *m_clock;
    DisplayOptions m_options;
    ApplicationController *m_controller = nullptr;
    QLabel *m_status;
};

} // namespace rail::ui
