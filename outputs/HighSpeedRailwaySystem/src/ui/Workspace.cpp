// 工作区只管理页面生命周期和数据来源切换，所有交易仍由原对话框发起。
#include "ui/MainWindow.h"
#include "infrastructure/ApplicationController.h"
#include "ui/Theme.h"
#include "ui/dialogs/OperationLogsDialog.h"
#include "ui/dialogs/OrdersDialog.h"
#include "ui/dialogs/TrainEditorDialog.h"
#include "ui/dialogs/TrainSearchDialog.h"
#include "ui/dialogs/TransferSearchDialog.h"
#include "ui/dialogs/WaitlistDialog.h"
#include "ui/pages/DashboardPage.h"
#include "ui/pages/SeatBoard.h"
#include "ui/pages/StatisticsPage.h"
#include "ui/pages/TrainManagementPage.h"
#include "ui/widgets/Sidebar.h"
#include <QComboBox>
#include <QDateEdit>
#include <QDesktopServices>
#include <QFileDialog>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QStackedWidget>
#include <QUrl>
#include <QVBoxLayout>

namespace rail::ui {
namespace {
// 按当前视口给页面分配空间。隐藏页的换行提示高度不应决定当前页高度。
// 页面比窗口大时只滚动内容区，保留导航、时钟与数据状态。
class PageViewport final : public QScrollArea {
public:
    void fit() {
        if (widget()) widget()->resize(viewport()->size().expandedTo(widget()->minimumSize()));
    }
private:
    void resizeEvent(QResizeEvent *event) override {
        QScrollArea::resizeEvent(event);
        fit();
    }
};
} // namespace
void MainWindow::useWorkspace(const QString &practicePath, const QString &localPath, bool admin)
{
    if (m_embedded || !m_controller || m_controller->isDemo()) return;
    m_embedded = true;
    m_admin = admin;
    if (m_admin) {
        for (const QString id : {"searchEntry","transferEntry"})
            m_sidebar->findChild<QPushButton *>(id)->hide();
        auto rename = [this](const QString &entry, const QString &name) {
            auto *item = m_sidebar->findChild<QPushButton *>(entry);
            item->setAccessibleName(name);
            item->setText("   " + name);
            item->setToolTip(name);
        };
        rename("ordersEntry","全部订单");
        rename("homeEntry","经营概览");
        rename("seatEntry","区间库存");
        for (auto *label : findChild<QFrame *>("header")->findChildren<QLabel *>())
            if (label->text()=="本地用户") label->setText("管理员");
    }
    for (const QString id : {"home", "seat"}) {
        auto *entry = m_sidebar->findChild<QPushButton *>(id + "Entry");
        entry->show();
        entry->setEnabled(true);
        entry->setCursor(Qt::PointingHandCursor);
        entry->setToolTip(entry->accessibleName());
        connect(entry, &QPushButton::clicked, this, [this,id]{ navigate(id); });
    }
    setupWorkspaceMenu(practicePath, localPath);
    if (!m_admin) setupQuickSearch();
    else {
        findChild<QFrame *>("footer")->hide();
        auto *logout = new QPushButton("退出管理");
        logout->setObjectName("logout");
        logout->setProperty("role","outline");
        findChild<QFrame *>("header")->layout()->addWidget(logout);
        connect(logout,&QPushButton::clicked,this,&MainWindow::logoutRequested);
    }
    // 固定导航和状态栏，只让内容区滚动，窄屏仍可直接切换业务页。
    auto *viewport = static_cast<QScrollArea *>(centralWidget());
    auto *workspace = viewport->takeWidget();
    workspace->setMinimumSize(0,0);
    auto *content = new PageViewport;
    content->setFrameShape(QFrame::NoFrame);
    m_pages->layout()->setSizeConstraint(QLayout::SetNoConstraint);
    content->setObjectName("pageViewport");
    delete workspace->layout()->replaceWidget(m_pages, content);
    content->setWidget(m_pages);
    setCentralWidget(workspace);
    workspace->show();
    adaptWorkspace();
    navigate("home");
}

void MainWindow::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);
    if (m_embedded) adaptWorkspace();
}

void MainWindow::adaptWorkspace()
{
    const bool small = width() < 1190;
    if (m_small != small) {
        m_small = small;
        m_toggle->setChecked(small);
        m_sidebar->setCompact(small,false);
    }
    m_date->setVisible(width() >= 1100);
    for (auto *child : findChild<QFrame *>("header")->findChildren<QWidget *>(Qt::FindDirectChildrenOnly))
        if (child->property("wide").toBool()) child->setVisible(!small);
    for (auto *item : m_sidebar->findChildren<QPushButton *>())
        item->setFixedHeight(height() < 680 ? 34 : 44);
    m_sidebar->layout()->setSpacing(height() < 680 ? 1 : tokens::unit);
    auto *header = findChild<QFrame *>("header");
    header->setFixedHeight(height() < 680 ? 56 : 74);
    m_toggle->setVisible(width() >= 1040);
    if (width() < 1040 && !m_toggle->isChecked()) m_toggle->setChecked(true);
}

void MainWindow::setupWorkspaceMenu(const QString &practicePath, const QString &localPath)
{
    auto *row = static_cast<QHBoxLayout *>(findChild<QFrame *>("header")->layout());
    for (int i = row->count()-3; i < row->count(); ++i)
        if (auto *w = row->itemAt(i)->widget()) w->setProperty("wide", true);
    auto *switcher = new QPushButton(m_controller->isPractice() ? "内置线路" : "本地工作区");
    switcher->setObjectName("workspaceMenu");
    switcher->setProperty("role", "outline");
    switcher->setToolTip(m_controller->dataDirectory());
    row->insertWidget(3, switcher);
    auto *menu = new QMenu(switcher);
    switcher->setMenu(menu);
    menu->addAction("系统信息与备份", this, &MainWindow::showInformation);
    menu->addAction("在文件管理器中打开", this, [this] {
        const auto path = m_controller->dataDirectory();
        if (!QDir().mkpath(path) || !QDesktopServices::openUrl(QUrl::fromLocalFile(path)))
            QMessageBox::warning(this, "无法打开目录", path);
    });
    menu->addSeparator();
    auto switchTo = [this,menu](const QString &text, const QString &path) {
        auto *action = menu->addAction(text, this, [this,path]{ emit workspaceRequested(path); });
        action->setEnabled(QDir(path) != QDir(m_controller->dataDirectory()));
    };
    switchTo("内置线路", practicePath);
    switchTo("本地数据目录", localPath);
    menu->addAction("打开其他数据目录…", this, [this] {
        const auto folder = QFileDialog::getExistingDirectory(this, "选择已有票务目录，或新建空文件夹");
        if (!folder.isEmpty()) emit workspaceRequested(folder);
    });
    m_demo->hide();
    auto *analytics = findChild<QPushButton *>("analyticsDemo");
    analytics->hide();

    if (m_controller->isPractice()) {
        auto *extend = new QPushButton("补充班次");
        extend->setObjectName("extendSchedule");
        extend->setToolTip("按所选起始日期追加一周模拟车次，已有班次和交易保留");
        connect(extend, &QPushButton::clicked, this, &MainWindow::extendSchedule);
        row->insertWidget(4, extend);
    }
}

void MainWindow::extendSchedule()
{
    QDialog dialog(this);
    dialog.setWindowTitle("补充模拟班次");
    auto *layout = new QVBoxLayout(&dialog);
    layout->addWidget(theme::label("选择起始日，连续排班 7 天", "heading"));
    layout->addWidget(theme::label("只添加缺少的模拟班次，已有车次与订单保持不变。", "secondary"));
    auto date = m_controller->now().toOffsetFromUtc(28800).date();
    for (const auto &run : m_controller->admin().list())
        if (run.runID.startsWith("SIM-")) date = qMax(date, run.serviceDate.addDays(1));
    auto *start = new QDateEdit(date);
    start->setObjectName("scheduleStart");
    start->setDisplayFormat("yyyy-MM-dd");
    start->setCalendarPopup(true);
    layout->addWidget(start);
    auto *message = theme::label({}, "ticketError");
    layout->addWidget(message);
    auto *preview = new QPushButton("查看新增计划");
    preview->setObjectName("schedulePreview");
    preview->setProperty("role","primary");
    layout->addWidget(preview);
    connect(preview, &QPushButton::clicked, &dialog, [&] {
        AdminRequest request;
        auto result = m_controller->practicePlans(start->date(), request);
        if (!result.ok()) message->setText(result.message);
        else if (confirmPlan(*m_controller, request, &dialog)) dialog.accept();
    });
    dialog.exec();
}

// 常驻首页。离开业务页时释放其计时器和搜索任务，避免后台页面持续刷新。
void MainWindow::showPage(QDialog *page, const QString &id)
{
    if (!m_embedded) {
        if (page) { page->exec(); delete page; }
        refreshStatus();
        return;
    }
    if (m_pages->currentIndex() > 0) {
        auto *old = m_pages->currentWidget();
        m_pages->removeWidget(old);
        old->deleteLater();
    }
    if (page) {
        page->setWindowFlags(Qt::Widget);
        // 嵌入后表格和时间轴各自滚动，不让独立对话框的最小尺寸挤掉操作栏。
        page->setMinimumSize(0,0);
        if (id == "seat" || id == "transfer" || id == "train") {
            page->layout()->setContentsMargins(14, 10, 14, 10);
            page->layout()->setSpacing(8);
        }
        page->setProperty("section", id);
        m_pages->addWidget(page);
        m_pages->setCurrentWidget(page);
        connect(page, &QDialog::finished, this, [this,page]{
            if (page == m_pages->currentWidget()) navigate("home");
        });
    } else {
        m_pages->setCurrentIndex(0);
        findChild<DashboardPage *>()->refresh(*m_controller, true);
    }
    m_sidebar->findChild<QPushButton *>(id + "Entry")->setFocus(Qt::OtherFocusReason);
    auto *viewport = findChild<QScrollArea *>("pageViewport");
    viewport->verticalScrollBar()->setValue(0);
    viewport->horizontalScrollBar()->setValue(0);
    const QSize minimum = m_pages->currentWidget()->minimumSizeHint();
    m_pages->setMinimumSize(qMax(minimum.width(), page ? 860 : 800),
                            page ? qMax(460, minimum.height()) : qMax(608, minimum.height()));
    static_cast<PageViewport *>(viewport)->fit();
    m_sidebar->select(id);
    m_heading->setText(m_sidebar->findChild<QPushButton *>(id + "Entry")->accessibleName());
    refreshStatus();
}

void MainWindow::navigate(const QString &id, std::optional<TrainSearchQuery> initial)
{
    auto &app = *m_controller;
    if (id == "home") return showPage(nullptr, id);
    if (id == "train") return showPage(new TrainManagementPage(app,this), id);
    if (m_embedded && (!app.trainStatus().ok() || !app.trainCount())) {
        const bool empty = app.trainStatus().ok() || app.trainStatus().code == ServiceResult::Code::NotFound;
        auto *page = new QDialog(this);
        auto *layout = new QVBoxLayout(page);
        layout->setAlignment(Qt::AlignCenter);
        layout->addWidget(theme::label(empty ? "当前目录还没有车次" : "请先恢复业务数据", "heading"));
        auto *hint = theme::label(empty ? "新建或导入车次即可开始。也可从顶部工作区菜单切换到内置线路。"
                                       : app.trainStatus().message, "secondary");
        hint->setWordWrap(true);
        hint->setMaximumWidth(560);
        layout->addWidget(hint);
        auto *button = new QPushButton(empty ? "打开车次管理" : "查看数据与恢复");
        button->setObjectName("setupData");
        button->setProperty("role","primary");
        layout->addWidget(button);
        connect(button, &QPushButton::clicked, page, [this,empty]{
            if (empty) navigate("train");
            else showInformation();
        });
        return showPage(page, id);
    }
    if (id == "search") {
        auto *search = new TrainSearchDialog(app,this);
        if (m_embedded) {
            search->useSeatMap(initial.value_or(app.suggestedQuery()));
            connect(search, &TrainSearchDialog::transferRequested, this,
                    [this](const TrainSearchQuery &query){ navigate("transfer", query); });
        }
        return showPage(search, id);
    }
    if (id == "transfer") return showPage(new TransferSearchDialog(app,this,initial), id);
    if (id == "orders" || id == "wait") {
        const bool waiting = id == "wait";
        QDialog *page = waiting ? static_cast<QDialog *>(new WaitlistDialog(app,this)) : new OrdersDialog(app,this);
        if (m_embedded && !m_admin) {
            auto *action = new QPushButton(waiting ? "查车次申请候补" : "购买车票");
            action->setObjectName("chooseTrain");
            action->setProperty("role","outline");
            page->layout()->itemAt(0)->layout()->addWidget(action);
            connect(action, &QPushButton::clicked, page, [this,waiting] {
                auto query = m_controller->suggestedQuery();
                if (waiting) query.mode = TrainSearchMode::Timetable;
                navigate("search", query);
            });
        }
        return showPage(page, id);
    }
    if (id == "seat") {
        auto *board = new SeatBoard(app,this);
        if (m_admin) {
            board->findChild<QPushButton *>("boardWait")->hide();
            board->findChild<QPushButton *>("boardBuy")->hide();
        }
        return showPage(board,id);
    }
    if (id == "chart") return showPage(new StatisticsPage(app,this), id);
    if (id == "log") return showPage(new OperationLogsDialog(app,this), id);
}

void MainWindow::setupQuickSearch()
{
    auto *dashboard = findChild<DashboardPage *>();
    auto *panel = new QFrame;
    panel->setObjectName("quickPanel");
    auto *row = new QHBoxLayout(panel);
    row->setContentsMargins(16, 10, 16, 10);
    row->setSpacing(10);
    auto *from = new QComboBox(panel);
    auto *to = new QComboBox(panel);
    from->setObjectName("quickFrom");
    to->setObjectName("quickTo");
    for (auto *field : {from,to}) {
        field->setEditable(true);
        field->setInsertPolicy(QComboBox::NoInsert);
        field->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    }
    auto *day = new QDateEdit;
    day->setCalendarPopup(true);
    day->setObjectName("quickDate");
    day->setDisplayFormat("yyyy-MM-dd");
    auto *swap = new QPushButton("⇄");
    swap->setObjectName("swapStations");
    swap->setAccessibleName("交换出发站和到达站");
    swap->setToolTip(swap->accessibleName());
    connect(swap, &QPushButton::clicked, panel, [from,to]{
        const auto old = from->currentText();
        from->setCurrentText(to->currentText());
        to->setCurrentText(old);
    });
    row->addWidget(theme::label("出发", "secondary"));
    row->addWidget(from,1);
    row->addWidget(swap);
    row->addWidget(theme::label("到达", "secondary"));
    row->addWidget(to,1);
    row->addWidget(day);
    auto *direct = new QPushButton("查直达");
    auto *transfer = new QPushButton("查换乘");
    direct->setObjectName("quickDirect");
    transfer->setObjectName("quickTransfer");
    direct->setProperty("role","primary");
    transfer->setProperty("role","outline");
    row->addWidget(direct);
    row->addWidget(transfer);
    auto *setup = new QPushButton("新建或导入车次");
    row->addWidget(setup);
    connect(setup,&QPushButton::clicked,panel,[this]{ navigate("train"); });
    auto populate = [=] {
        auto query = m_controller->suggestedQuery();
        auto names = m_controller->stationNames();
        const bool ready = m_controller->trainStatus().ok() && !names.isEmpty();
        setup->setVisible(!ready);
        if (m_controller->isPractice()) {
            const auto today = m_controller->now().toOffsetFromUtc(28800).date();
            if (auto *extend = findChild<QPushButton *>("extendSchedule"))
                extend->setText(!ready || query.serviceDate < today ? "补充可售班次" : "补充班次");
        }
        for (int i = 0; i < row->count()-1; ++i) row->itemAt(i)->widget()->setEnabled(ready);
        for (auto *field : {from,to}) {
            field->clear();
            field->addItems(names);
        }
        from->setCurrentText(query.startStation);
        to->setCurrentText(query.endStation);
        day->setDate(ready ? query.serviceDate : m_controller->now().date());
    };
    connect(m_controller,&ApplicationController::plansChanged,panel,populate);
    populate();
    for (auto *button : {direct,transfer}) {
        connect(button,&QPushButton::clicked,panel,[=] {
            auto query = m_controller->suggestedQuery();
            query.startStation = from->currentText().trimmed();
            query.endStation = to->currentText().trimmed();
            query.serviceDate = day->date();
            navigate(button == direct ? "search" : "transfer", query);
        });
    }
    auto *column = static_cast<QVBoxLayout *>(dashboard->layout());
    column->setContentsMargins(24, 12, 24, 12);
    // 首页单独压缩上下留白，为快速查询保留常用窗口尺寸下的操作空间。
    for (int i = 0; i < column->count(); ++i)
        if (auto *space = column->itemAt(i)->spacerItem()) space->changeSize(0, 10);
    dashboard->findChild<QWidget *>("banner")->setMinimumHeight(196);
    column->insertSpacing(2, 10);
    column->insertWidget(3, panel);
}
} // namespace rail::ui
