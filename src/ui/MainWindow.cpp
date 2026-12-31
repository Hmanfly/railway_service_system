// 建立桌面窗口布局，展示控制器的初始化结果并协调查询、设置和系统时钟。
#include "ui/MainWindow.h"

#include "infrastructure/ApplicationController.h"
#include "ui/Theme.h"
#include "ui/dialogs/TrainSearchDialog.h"
#include "ui/dialogs/TransferSearchDialog.h"
#include "ui/dialogs/WaitlistDialog.h"
#include "ui/dialogs/OperationLogsDialog.h"
#include "ui/dialogs/OrdersDialog.h"
#include "ui/pages/DashboardPage.h"
#include "ui/pages/StatisticsPage.h"
#include "ui/widgets/Sidebar.h"

#include <QApplication>
#include <QDateTime>
#include <QFormLayout>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QStackedWidget>
#include <QSysInfo>
#include <QScrollArea>
#include "ui/dialogs/BackupDialog.h"
#include "ui/pages/TrainManagementPage.h"
#include <QTimer>
#include <QVBoxLayout>

namespace rail::ui {
namespace {

QFrame *divider()
{
    auto *line = new QFrame;
    line->setProperty("role", "line");
    line->setFixedSize(1, 18);
    return line;
}

// 固定详情栏宽度并按实际字体为长路径预留换行高度。
void setDetailText(QLabel *label, const QString &text)
{
    label->setText(text);
    label->setFixedWidth(450);
    label->setMinimumHeight(label->heightForWidth(label->width()));
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent), m_sidebar(new Sidebar), m_toggle(new QPushButton),
      m_date(theme::label({}, "secondary")), m_clock(theme::label({}, "time"))
{
    setWindowTitle("Aurora Rail · 智能高铁票务管理系统");
    setWindowIcon(theme::icon("brand", tokens::cyan, 128));
    setMinimumSize(1200, 760);
    resize(1440, 900);

    auto *workspace = new QWidget;
    workspace->setObjectName("workspace");
    setCentralWidget(workspace);
    auto *root = new QHBoxLayout(workspace);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    root->addWidget(m_sidebar);

    auto *column = new QVBoxLayout;
    column->setSpacing(0);
    column->addWidget(createHeader());
    auto *pages = m_pages = new QStackedWidget;
    auto *dashboard = new DashboardPage;
    pages->addWidget(dashboard);
    column->addWidget(pages, 1);
    column->addWidget(createFooter());
    root->addLayout(column, 1);

    connect(m_sidebar, &Sidebar::settingsRequested, this, &MainWindow::showSettings);
    connect(dashboard, &DashboardPage::informationRequested, this, &MainWindow::showInformation);
    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &MainWindow::updateClock);
    workspace->setFocus();
    timer->start(1000);
    updateClock();
}

MainWindow::MainWindow(ApplicationController &controller, QWidget *parent)
    : MainWindow(parent)
{
    m_controller = &controller;
    auto *workspace=takeCentralWidget();
    auto *viewport=new QScrollArea;
    viewport->setFrameShape(QFrame::NoFrame);
    viewport->setWidgetResizable(true);
    workspace->setMinimumSize(1180,735);
    viewport->setWidget(workspace);
    setCentralWidget(viewport);
    setMinimumSize(960,580);
    m_sidebar->findChild<QPushButton *>("seatEntry")->hide();
    auto *admin=m_sidebar->findChild<QPushButton *>("trainEntry");
    admin->setEnabled(true);
    admin->setCursor(Qt::PointingHandCursor);
    admin->setToolTip("管理员 · 运行计划、引用检查与导入导出");
    connect(admin, &QPushButton::clicked, this, [this]{ navigate("train"); });
    connect(&controller,&ApplicationController::plansChanged,this,[this]{
        findChild<DashboardPage *>()->refresh(*m_controller,true);
        refreshStatus();
    });
    connect(&controller,&ApplicationController::recordsChanged,this,[this]{
        findChild<DashboardPage *>()->refresh(*m_controller);
        refreshStatus();
    });
    connect(&controller,&ApplicationController::preferencesChanged,this,[this]{
        m_options={m_controller->settings().animationEnabled,m_controller->settings().showSeconds};
        findChild<DashboardPage *>()->refresh(*m_controller,true);
        updateClock();
    });
    auto *entry=m_sidebar->findChild<QPushButton *>("chartEntry");
    entry->setEnabled(true);
    entry->setToolTip("经营与调度分析");
    connect(entry, &QPushButton::clicked, this, [this]{ navigate("chart"); });
    m_demo->setVisible(!controller.isDemo());
    auto *analytics=findChild<QPushButton *>("analyticsDemo");
    analytics->setVisible(!controller.isDemo());
    connect(analytics,&QPushButton::clicked,this,[this] {
        auto example=ApplicationController::statisticsDemo(m_options.animations);
        if (!example.trainStatus().ok()) {
            QMessageBox::warning(this,"经营演示加载失败",example.trainStatus().message);
            return;
        }
        QDialog host(this);
        host.setWindowTitle("经营演示 · 课程模拟数据，关闭后清除");
        auto *layout=new QVBoxLayout(&host);
        layout->setContentsMargins(0,0,0,0);
        auto *demo=new MainWindow(example,&host);
        demo->setWindowFlags(Qt::Widget);
        layout->addWidget(demo);
        host.resize(size());
        host.exec();
        refreshStatus();
    });
    connect(m_demo, &QPushButton::clicked, this, &MainWindow::showDemo);
    m_options = {controller.settings().animationEnabled, controller.settings().showSeconds};
    connect(m_sidebar, &Sidebar::ordersRequested, this, [this]{ navigate("orders"); });
    connect(m_sidebar, &Sidebar::waitRequested, this, [this]{ navigate("wait"); });
    connect(m_sidebar, &Sidebar::logsRequested, this, [this]{ navigate("log"); });
    connect(m_sidebar, &Sidebar::transferRequested, this, [this]{ navigate("transfer"); });
    connect(m_sidebar, &Sidebar::searchRequested, this, [this]{ navigate("search"); });
    connect(&controller, &ApplicationController::waitlistChanged, this, &MainWindow::refreshStatus);
    refreshStatus();
    updateClock();
}

QWidget *MainWindow::createHeader()
{
    auto *header = new QFrame;
    header->setObjectName("header");
    header->setFixedHeight(74);
    auto *row = new QHBoxLayout(header);
    row->setContentsMargins(tokens::large, 0, tokens::gutter, 0);
    row->setSpacing(tokens::gap);

    m_toggle->setObjectName("toggleSidebar");
    m_toggle->setProperty("role", "compact");
    m_toggle->setIcon(theme::icon("menu", tokens::secondary, 22));
    m_toggle->setIconSize(QSize(22, 22));
    m_toggle->setCheckable(true);
    m_toggle->setAccessibleName("收起侧栏");
    m_toggle->setToolTip("收起侧栏");
    m_toggle->setCursor(Qt::PointingHandCursor);
    connect(m_toggle, &QPushButton::toggled, this, [this](bool compact) {
        m_toggle->setAccessibleName(compact ? "展开侧栏" : "收起侧栏");
        m_toggle->setToolTip(m_toggle->accessibleName());
        m_sidebar->setCompact(compact, m_options.animations);
    });
    row->addWidget(m_toggle);
    row->addWidget(divider());
    m_heading = theme::label("系统首页", "heading");
    row->addWidget(m_heading);
    m_demo = new QPushButton("课程演示");
    m_demo->setObjectName("demoEntry");
    m_demo->setProperty("role", "outline");
    m_demo->setToolTip("打开独立的课程设计测试数据，不修改本地库存");
    m_demo->hide();
    row->addWidget(m_demo);
    auto *analytics=new QPushButton("经营演示");
    analytics->setObjectName("analyticsDemo");
    analytics->setProperty("role","outline");
    analytics->setToolTip("在独立临时目录重放跨日交易，进入票务统计查看经营数据");
    analytics->hide();
    row->addWidget(analytics);
    row->addStretch();

    auto *calendar = new QLabel;
    calendar->setPixmap(theme::icon("calendar").pixmap(19, 19));
    row->addWidget(calendar);
    m_date->setObjectName("localDate");
    m_clock->setObjectName("localTime");
    row->addWidget(m_date);
    row->addWidget(m_clock);
    row->addSpacing(tokens::small);
    row->addWidget(divider());
    row->addWidget(theme::badge("user", tokens::cyan, 36));
    row->addWidget(theme::label("本地用户", "body"));
    return header;
}

QWidget *MainWindow::createFooter()
{
    auto *footer = new QFrame;
    footer->setObjectName("footer");
    footer->setFixedHeight(42);
    auto *row = new QHBoxLayout(footer);
    row->setContentsMargins(tokens::gutter, 0, tokens::gutter, 0);
    row->setSpacing(tokens::gap);
    row->addWidget(theme::label("●  本地运行中", "status"));
    row->addWidget(divider());
    row->addWidget(theme::label(QString("Qt %1").arg(qVersion()), "caption"));
    m_status = theme::label({}, "caption");
    m_status->setObjectName("dataStatus");
    row->addWidget(m_status);
    row->addStretch();
    row->addWidget(theme::label("Aurora Rail   v" + qApp->applicationVersion(), "caption"));
    return footer;
}

void MainWindow::updateClock()
{
    // 每次重新读取系统时钟，避免应用从休眠恢复后发生累计偏移。
    const auto now = m_controller ? m_controller->now().toOffsetFromUtc(28800) : QDateTime::currentDateTime();
    if (m_controller) findChild<DashboardPage *>()->refresh(*m_controller);
    const QLocale locale(QLocale::Chinese, QLocale::China);
    m_date->setText(locale.toString(now.date(), "yyyy年M月d日  dddd"));
    m_clock->setText(now.time().toString(m_options.showSeconds ? "HH:mm:ss" : "HH:mm"));
}

void MainWindow::refreshStatus()
{
    const auto &trains = m_controller->trainStatus();
    const auto &settings = m_controller->settingsStatus();
    QString summary = trains.message;
    if (trains.code == ServiceResult::Code::NotFound)
        summary = "未找到 trains.json，请在系统信息中查看数据目录";
    else if (trains.code == ServiceResult::Code::InventoryUnavailable)
        summary = "库存尚未恢复，请查看系统信息";
    else if (!trains.ok())
        summary = "车次加载失败，请查看系统信息";
    if (trains.ok() && !summary.contains("备份"))
        summary = QString("已加载 %1 个车次实例  ·  %2 笔订单")
                      .arg(m_controller->trainCount()).arg(m_controller->orderCount());
    if (!settings.ok())
        summary += "  ·  设置异常，请查看系统信息";
    if (trains.ok() && !m_controller->schedulerStatus().ok()) summary += "  ·  候补调度暂停，请查看候补管理";
    else if (trains.ok() && m_controller->lastScan().revision) {
        for (const auto &attempt : m_controller->lastScan().attempts)
            if (!attempt.orderID.isEmpty()) { summary += "  ·  候补已兑现，请在候补管理查看凭证"; break; }
    }
    m_status->setText(summary);
    m_status->setToolTip(trains.message + "\n" + settings.message);
    if (m_embedded && trains.code == ServiceResult::Code::NotFound)
        m_status->setText("暂无车次，请到车次管理新建或导入运行计划");
    m_sidebar->setSearchAvailable(m_embedded || (trains.ok() && m_controller->trainCount() > 0));
}

void MainWindow::showDemo()
{
    auto example = ApplicationController::courseDemo(m_options.animations);
    if (!example.trainStatus().ok()) {
        QMessageBox::warning(this, "演示加载失败", example.trainStatus().message);
        return;
    }
    TrainSearchDialog dialog(example, this);
    dialog.exec();
}

void MainWindow::showSettings()
{
    const auto defaults = m_controller ? m_controller->settings() : SystemSettings{};
    SettingsDialog dialog(m_options, this, m_controller && !m_controller->isDemo() ? defaults.maxSearchResults : 0, defaults);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const auto options = dialog.options();
    if (m_controller && !m_controller->isDemo()) {
        auto candidate = m_controller->settings();
        candidate.animationEnabled = options.animations;
        candidate.showSeconds = options.showSeconds;
        dialog.applyQuerySettings(candidate);
        const auto saved = m_controller->saveSettings(candidate);
        if (!saved.ok()) {
            QMessageBox::warning(this, "设置未保存", saved.message);
            return;
        }
        refreshStatus();
    }
    if (m_embedded && m_pages->currentIndex() > 0)
        navigate(m_pages->currentWidget()->property("section").toString());
    m_options = options;
    m_sidebar->setCompact(m_toggle->isChecked(), false);
    updateClock();
}

void MainWindow::showInformation()
{
    QDialog dialog(this);
    dialog.setObjectName("informationDialog");
    dialog.setWindowTitle("系统信息");
    dialog.setMinimumWidth(420);
    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(tokens::large, tokens::large, tokens::large, tokens::large);
    layout->setSpacing(tokens::large);
    layout->addWidget(theme::label("Aurora Rail", "heading"));
    auto *details = new QFormLayout;
    details->setHorizontalSpacing(tokens::gutter);
    details->setVerticalSpacing(tokens::medium);
    details->addRow("应用版本", theme::label(qApp->applicationVersion(), "secondary"));
    details->addRow("操作系统", theme::label(QSysInfo::prettyProductName(), "secondary"));
    details->addRow("处理器架构", theme::label(QSysInfo::currentCpuArchitecture(), "secondary"));
    details->addRow("Qt 运行库", theme::label(qVersion(), "secondary"));
    layout->addLayout(details);
    if (m_controller) {
        dialog.setMinimumWidth(620);
        auto addDetail = [details](const QString &title, const QString &text) {
            auto *label = theme::label({}, "secondary");
            label->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
            label->setWordWrap(true);
            setDetailText(label, text);
            details->addRow(title, label);
            return label;
        };
        addDetail("数据目录", m_controller->dataDirectory());
        const auto &settings = m_controller->settingsStatus();
        addDetail("本地设置", settings.message.isEmpty() ? "已加载本地设置" : settings.message);
        auto *status = addDetail("车次与订单", m_controller->trainStatus().ok()
                                 ? m_status->text() : m_controller->trainStatus().message);
        layout->addWidget(theme::label("将 trains.json 放入数据目录后可重新加载。\n"
                                       "文件损坏时请先保留原件，再检查 backup 目录。", "caption"));
        auto *reload = new QPushButton("重新加载车次");
        reload->setObjectName("reloadTrains");
        connect(reload, &QPushButton::clicked, &dialog, [this, status] {
            setDetailText(status, m_controller->reloadTrains().message);
            findChild<DashboardPage *>()->refresh(*m_controller,true);
            refreshStatus();
        });
        auto *row=new QHBoxLayout;
        auto *backup=new QPushButton("数据与恢复");
        backup->setObjectName("backupEntry");
        connect(backup,&QPushButton::clicked,&dialog,[this,&dialog,status]{
            BackupDialog(*m_controller,&dialog).exec();
            setDetailText(status,m_controller->trainStatus().message);
        });
        row->addWidget(reload);row->addWidget(backup);layout->addLayout(row);
    }
    auto *close = new QPushButton("关闭");
    close->setProperty("role", "primary");
    layout->addWidget(close, 0, Qt::AlignRight);
    connect(close, &QPushButton::clicked, &dialog, &QDialog::accept);
    dialog.exec();
}

} // namespace rail::ui
