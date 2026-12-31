// 以实际站名和上车日期发起查询，忠实显示服务层返回的稳定顺序和整数分票价。
#include "ui/dialogs/TrainSearchDialog.h"
#include "ui/dialogs/TransferSearchDialog.h"

#include "infrastructure/ApplicationController.h"
#include "ui/Theme.h"
#include "ui/dialogs/SeatInventoryDialog.h"

#include "ui/dialogs/BookingDialog.h"
#include "ui/dialogs/WaitlistDialog.h"
#include "ui/dialogs/OperationLogsDialog.h"
#include "ui/dialogs/OrdersDialog.h"
#include "ui/dialogs/WaitRequestDialog.h"
#include "services/OrderRules.h"
#include "services/DeadlineService.h"
#include "TicketText.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDateEdit>
#include <QGridLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QTimer>

namespace rail::ui {

// 保留只读控制器构造路径。只有可写控制器能够打开正式提交流程。
TrainSearchDialog::TrainSearchDialog(ApplicationController &controller, QWidget *parent)
    : TrainSearchDialog(static_cast<const ApplicationController &>(controller), parent)
{
    m_writer = &controller;
    m_orders->show();
    m_book->show();
    m_join->show();
    m_queue->show();
    m_logs->show();
    connect(&controller, &ApplicationController::recordsChanged,this,[this]{if (m_displayRevision!=m_controller.revision()) search();});
    connect(&controller, &ApplicationController::plansChanged,this,[this]{
        for (auto *field:{m_from,m_to}) {
            auto text=field->currentText();
            QSignalBlocker guard(field);
            field->clear();field->addItems(m_controller.stationNames());field->setCurrentText(text);
        }
        search();
    });
    connect(&controller, &ApplicationController::waitlistChanged, this, [this] { search(); notice(); });
    connect(&controller, &ApplicationController::releaseCommitted, this, &TrainSearchDialog::notice);
    notice();
    updateActions();
}

TrainSearchDialog::TrainSearchDialog(const ApplicationController &controller, QWidget *parent)
    : QDialog(parent), m_controller(controller), m_from(new QComboBox), m_to(new QComboBox),
      m_date(new QDateEdit), m_seatClass(new QComboBox), m_sort(new QComboBox),
      m_table(new QTableWidget), m_summary(theme::label({}, "secondary")), m_people(new QSpinBox),
      m_timetable(new QCheckBox("完整时刻（含余票不足）")), m_inventory(new QPushButton("查看区间库存"))
{
    setObjectName("directSearchDialog");
    setWindowTitle(controller.isDemo() ? "直达查询 · 课程设计测试数据" : "直达车次查询");
    resize(1080, 540);
    setMinimumSize(960, 450);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(tokens::large, tokens::large, tokens::large, tokens::large);
    layout->setSpacing(tokens::gap);
    auto *title = new QHBoxLayout;
    title->addWidget(theme::label("直达车次", "heading"));
    title->addStretch();
    auto *transfer = new QPushButton("中转换乘");
    transfer->setObjectName("openTransfers");
    transfer->setProperty("role", "outline");
    title->addWidget(transfer);
    connect(transfer, &QPushButton::clicked, this, [this] {
        const TrainSearchQuery initial{m_from->currentText(), m_to->currentText(), m_date->date(),
                                       SeatClass(m_seatClass->currentData().toInt()), m_people->value()};
        if (m_seatMap) { emit transferRequested(initial); return; }
        if (m_writer) {
            TransferSearchDialog(*m_writer, this, initial).exec();
            search();
            notice();
        } else TransferSearchDialog(m_controller, this, initial).exec();
    });
    m_queue = new QPushButton("候补中心");
    m_queue->setObjectName("showWaitlist");
    m_logs = new QPushButton("操作日志");
    m_logs->setObjectName("showLogs");
    for (auto *button : {m_queue, m_logs}) { title->addWidget(button); button->hide(); }
    connect(m_queue, &QPushButton::clicked, this, [this] {
        if (!m_writer || m_passenger) return;
        WaitlistDialog(*m_writer, this).exec();
        search();
        notice();
    });
    connect(m_logs, &QPushButton::clicked, this, [this] {
        if (m_writer && !m_passenger) OperationLogsDialog(*m_writer, this).exec();
    });
    title->addWidget(theme::label(controller.isDemo() ? "课程设计测试数据  ·  虚构线路" : "本地库存", "chip"));
    auto *toolbar = new QWidget;
    toolbar->setObjectName("directToolbar");
    title->setContentsMargins(0,0,0,0);
    toolbar->setLayout(title);
    layout->addWidget(toolbar);

    m_notice = theme::label({}, "current");
    m_notice->setObjectName("waitNotice");
    m_notice->hide();
    layout->addWidget(m_notice);
    configureInputs();
    auto *controls = new QGridLayout;
    controls->setHorizontalSpacing(tokens::medium);
    controls->setVerticalSpacing(tokens::small);
    const auto field = [controls](int column, const QString &title, QWidget *input) {
        input->setAccessibleName(title);
        controls->addWidget(theme::label(title, "caption"), 0, column);
        controls->addWidget(input, 1, column);
        controls->setColumnStretch(column, 1);
    };
    field(0, "出发站", m_from);
    field(1, "到达站", m_to);
    field(2, "上车日期", m_date);
    field(3, "席别", m_seatClass);
    field(4, "乘车人数", m_people);
    field(5, "排序方式", m_sort);
    controls->setColumnStretch(4, 0);
    auto *submit = new QPushButton("查询");
    submit->setObjectName("searchButton");
    submit->setProperty("role", "primary");
    submit->setDefault(true);
    connect(submit, &QPushButton::clicked, this, &TrainSearchDialog::search);
    controls->addWidget(submit, 1, 6);
    auto *form = new QWidget;
    form->setObjectName("directForm");
    controls->setContentsMargins(0,0,0,0);
    form->setLayout(controls);
    layout->addWidget(form);

    configureTable();
    m_summary->setObjectName("searchSummary");
    auto *info = new QHBoxLayout;
    info->setObjectName("directInfo");
    info->addWidget(m_summary, 1);
    info->addWidget(m_timetable);
    layout->addLayout(info);
    layout->addWidget(m_table, 1);
    auto *actions = new QHBoxLayout;
    actions->addWidget(theme::label("余票按同一座位全段可用计算，票价为单人价。", "caption"));
    actions->addStretch();
    m_inventory->setObjectName("showInventory");
    m_inventory->setProperty("role", "outline");
    m_orders = new QPushButton(controller.isDemo() ? "模拟订单" : "我的订单");
    m_orders->setObjectName("showOrders");
    m_orders->hide();
    actions->addWidget(m_orders);
    actions->addWidget(m_inventory);
    m_join = new QPushButton("候补 / 续程");
    m_join->setProperty("role", "outline");
    m_join->setObjectName("joinWaitlist");
    m_join->hide();
    connect(m_join, &QPushButton::clicked, this, &TrainSearchDialog::joinWaitlist);
    actions->addWidget(m_join);
    m_book = new QPushButton(controller.isDemo() ? "模拟购票" : "立即购票");
    m_book->setObjectName("bookSelected");
    m_book->setProperty("role", "primary");
    m_book->hide();
    actions->addWidget(m_book);
    connect(m_table, &QTableWidget::currentCellChanged, this, &TrainSearchDialog::updateActions);
    connect(m_book, &QPushButton::clicked, this, &TrainSearchDialog::book);
    connect(m_orders, &QPushButton::clicked, this, [this] {
        if (!m_writer || m_passenger) return;
        OrdersDialog dialog(*m_writer, this);
        dialog.exec();
        search(); // 退票可能使售罄车次重新满足当前人数。
    });
    layout->addLayout(actions);

    // 修改检索条件即清除旧行，避免把前一次的票价误读为当前区间或席别的价格。
    const auto invalidate = [this] {
        m_table->setRowCount(0);
        m_results.clear();
        updateActions();
        m_inventory->setEnabled(false);
        m_summary->setText("条件已更改，请重新查询。");
    };
    connect(m_from, &QComboBox::currentTextChanged, this, invalidate);
    connect(m_to, &QComboBox::currentTextChanged, this, invalidate);
    connect(m_date, &QDateEdit::dateChanged, this, invalidate);
    connect(m_seatClass, &QComboBox::currentIndexChanged, this, invalidate);
    connect(m_people, &QSpinBox::valueChanged, this, invalidate);
    connect(m_timetable, &QCheckBox::toggled, this, &TrainSearchDialog::search);
    connect(m_inventory, &QPushButton::clicked, this, &TrainSearchDialog::showInventory);
    connect(m_table, &QTableWidget::cellDoubleClicked, this, &TrainSearchDialog::showInventory);
    connect(m_sort, &QComboBox::currentIndexChanged, this, &TrainSearchDialog::search);
    search();
}

// 共享首页提供查询条件，结果页仅保留排序、候补和购票。
void TrainSearchDialog::showPassengerResults(const TrainSearchQuery &initial)
{
    m_passenger = true;
    findChild<QWidget *>("directToolbar")->hide();
    findChild<QWidget *>("directForm")->hide();
    findChild<QHBoxLayout *>("directInfo")->addWidget(m_sort);
    m_sort->show();
    m_timetable->setText("含候补车次");
    m_summary->setWordWrap(true);
    m_table->horizontalHeader()->setMinimumSectionSize(70);
    m_inventory->hide();
    m_notice->clear();
    m_notice->hide();
    disconnect(m_table, &QTableWidget::cellDoubleClicked, this, &TrainSearchDialog::showInventory);
    connect(m_table, &QTableWidget::cellDoubleClicked, this, [this] {
        if (m_book->isEnabled()) book();
        else if (m_join->isEnabled()) joinWaitlist();
    });
    useSeatMap(initial);
}

void TrainSearchDialog::useSeatMap(const TrainSearchQuery &initial)
{
    m_seatMap = true;
    m_book->setText("选座购票");
    // 跨过开车截止点时只更新状态，不改变用户选中行或启动新的文件查询。
    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this] {
        for (int i = 0; i < m_results.size(); ++i) {
            if (DeadlineService::departureCutoff(m_results.at(i).departureTime, m_controller.settings()) <= m_controller.now()) {
                if (auto *cell = m_table->item(i, 6)) {
                    cell->setText("停止售票");
                    cell->setForeground(QColor(tokens::muted));
                }
            }
        }
        updateActions();
    });
    timer->start(1000);
    m_from->setCurrentText(initial.startStation);
    m_to->setCurrentText(initial.endStation);
    m_date->setDate(initial.serviceDate);
    m_seatClass->setCurrentIndex(m_seatClass->findData(int(initial.seatClass)));
    m_people->setValue(initial.passengerCount);
    m_queue->hide();
    m_logs->hide();
    m_orders->hide();
    m_timetable->setChecked(initial.mode == TrainSearchMode::Timetable);
    search();
}

void TrainSearchDialog::configureInputs()
{
    const auto names = m_controller.stationNames();
    m_from->setObjectName("startStation");
    m_to->setObjectName("endStation");
    for (auto *station : {m_from, m_to}) {
        station->setEditable(true);
        station->setInsertPolicy(QComboBox::NoInsert);
        station->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        station->addItems(names);
    }
    const auto query = m_controller.suggestedQuery();
    m_from->setCurrentText(query.startStation);
    m_to->setCurrentText(query.endStation);
    m_date->setObjectName("serviceDate");
    m_date->setDateRange(QDate(1, 1, 1), QDate(9999, 12, 31));
    m_date->setCalendarPopup(true);
    m_date->setDisplayFormat("yyyy-MM-dd");
    m_date->setDate(query.serviceDate);
    m_seatClass->setObjectName("seatClass");
    m_seatClass->addItem("二等座", static_cast<int>(SeatClass::Second));
    m_seatClass->addItem("一等座", static_cast<int>(SeatClass::First));
    m_seatClass->addItem("商务座", static_cast<int>(SeatClass::Business));
    m_seatClass->setCurrentIndex(m_seatClass->findData(static_cast<int>(query.seatClass)));
    m_sort->setObjectName("sortMode");
    m_sort->addItem("发车最早", static_cast<int>(TrainSortMode::DepartureTime));
    m_sort->addItem("用时最短", static_cast<int>(TrainSortMode::Duration));
    m_sort->addItem("票价最低", static_cast<int>(TrainSortMode::Fare));
    m_sort->addItem("余票最多", static_cast<int>(TrainSortMode::Availability));
    m_people->setObjectName("passengerCount");
    m_people->setRange(1, orders::maxPassengers);
    m_people->setFixedWidth(98);
    m_timetable->setObjectName("fullTimetable");
}

void TrainSearchDialog::configureTable()
{
    m_table->setObjectName("directResults");
    m_table->setColumnCount(7);
    m_table->setHorizontalHeaderLabels({"车次", "乘车区间", "发车时间", "到达时间", "用时", "票价", "区间余票"});
    m_table->horizontalHeader()->setFixedHeight(44);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_table->horizontalHeader()->setMinimumSectionSize(90);
    m_table->verticalHeader()->hide();
    m_table->verticalHeader()->setDefaultSectionSize(48);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setAlternatingRowColors(true);
    m_table->setShowGrid(false);
}

void TrainSearchDialog::search()
{
    m_displayRevision=m_controller.revision();
    const TrainSearchQuery query{m_from->currentText(), m_to->currentText(), m_date->date(),
                                 static_cast<SeatClass>(m_seatClass->currentData().toInt()),
                                 m_people->value(), m_timetable->isChecked()
                                     ? TrainSearchMode::Timetable : TrainSearchMode::AvailableOnly, m_passenger};
    const auto mode = static_cast<TrainSortMode>(m_sort->currentData().toInt());
    m_results.clear();
    const auto outcome = m_controller.search(query, mode, m_results);
    m_table->setRowCount(static_cast<int>(m_results.size()));
    m_inventory->setEnabled(!m_results.isEmpty());
    updateActions();
    if (!outcome.ok()) {
        m_summary->setText(outcome.message);
        return;
    }
    if (m_results.isEmpty()) {
        m_summary->setText(m_timetable->isChecked() ? "没有符合区间、日期和席别的直达车次。"
                                             : "没有余票充足的直达车次，可勾选上方选项查看候补。");
        return;
    }
    m_summary->setText(QString("显示 %1 趟  ·  %2  ·  %3  ·  最多显示 %4 趟")
                           .arg(m_results.size()).arg(m_seatClass->currentText())
                           .arg(m_sort->currentText()).arg(m_controller.settings().maxSearchResults));
    if (m_passenger) m_summary->setText(QString("直达 · %1 趟车次").arg(m_results.size()));
    for (int row = 0; row < m_results.size(); ++row)
        displayRow(row, m_results[row]);
    int preferred = -1;
    if (m_seatMap) {
        for (int i = 0; i < m_results.size(); ++i) {
            if (DeadlineService::departureCutoff(m_results.at(i).departureTime, m_controller.settings()) > m_controller.now()) {
                if (preferred < 0) preferred = i;
                continue;
            }
            m_table->item(i, 6)->setText("停止售票");
            m_table->item(i, 6)->setForeground(QColor(tokens::muted));
        }
    }
    m_table->selectRow(qMax(0, preferred));
    updateActions();
}

void TrainSearchDialog::updateActions()
{
    const auto index = m_table->currentRow();
    const bool selected = m_writer && index >= 0 && index < m_results.size();
    const bool valid = selected && (!m_seatMap ||
        DeadlineService::departureCutoff(m_results.at(index).departureTime, m_controller.settings()) > m_controller.now());
    m_join->setEnabled(valid && m_writer->schedulerStatus().ok());
    m_join->setText(valid && !m_results.at(index).satisfiesPassengerCount ? "申请候补" : "候补 / 续程");
    if (m_passenger) {
        m_join->setText("申请候补");
        m_join->setVisible(m_timetable->isChecked());
    }
    m_book->setEnabled(valid
                       && m_results.at(index).satisfiesPassengerCount);
}

void TrainSearchDialog::notice()
{
    if (m_passenger) return;
    QString text;
    if (!m_controller.schedulerStatus().ok()) text = m_controller.schedulerStatus().message;
    else if (m_controller.pendingCount()) text = "座位已释放，等待候补自动扫描。";
    else {
        for (const auto &a : m_controller.lastScan().attempts)
            if (!a.orderID.isEmpty()) { text = "候补已兑现，已生成 " + a.orderID + "。请在候补中心查看电子凭证。"; break; }
    }
    m_notice->setVisible(!text.isEmpty());
    m_notice->setText(text);
}

void TrainSearchDialog::joinWaitlist()
{
    const auto i = m_table->currentRow();
    if (!m_writer || i < 0 || i >= m_results.size()) return;
    // 旅客直接对选定行程候补。跨车次需求由中转结果提供，避免用户再次手工拼接。
    const auto trip = m_results.at(i);
    const auto type = SeatClass(m_seatClass->currentData().toInt());
    TransferRoute route;
    if (m_passenger) {
        const auto status = m_controller.directOffer(trip.runID,trip.fromIndex,trip.toIndex,type,m_people->value(),route);
        if (!status.ok()) { m_summary->setText(status.message); return; }
    }
    WaitRequestDialog dialog(*m_writer,trip,type,m_people->value(),this,m_passenger ? &route : nullptr);
    if (dialog.exec() == QDialog::Accepted) {
        if (m_passenger) {
            QMessageBox::information(this, "候补已提交", dialog.waitID() + "\n可在「我的订单」查看候补进度。");
            search();
            return;
        }
        WaitlistDialog(*m_writer, this, dialog.waitID()).exec();
        notice();
    }
}

void TrainSearchDialog::book()
{
    const auto index = m_table->currentRow();
    if (!m_writer || index < 0 || index >= m_results.size())
        return;
    const auto &trip = m_results.at(index);
    SeatInventoryView view;
    const auto type = SeatClass(m_seatClass->currentData().toInt());
    auto check = m_controller.inventory(trip.runID, trip.fromIndex, trip.toIndex, type, view);
    if (!check.ok() || view.availableSeatCount < m_people->value()) {
        search();
        m_summary->setText(check.ok() ? "当前区间余票不足" : check.message);
        return;
    }
    if (m_seatMap) {
        TransferRoute route;
        auto result = m_controller.directOffer(trip.runID, trip.fromIndex, trip.toIndex, type, m_people->value(), route);
        if (!result.ok()) { m_summary->setText(result.message); return; }
        BookingDialog(*m_writer, route, this).exec();
    } else {
        BookingDialog(*m_writer, trip, m_people->value(), view, this).exec();
    }
    // 用户可能直接关闭成功页。无论如何退出都重新查询，以免显示成交前的旧余票。
    search();
}

void TrainSearchDialog::showInventory()
{
    const int index = m_table->currentRow();
    if (index < 0 || index >= m_results.size())
        return;
    const auto &run = m_results.at(index);
    const auto type = static_cast<SeatClass>(m_seatClass->currentData().toInt());
    SeatInventoryView view;
    const auto status = m_controller.inventory(run.runID, run.fromIndex, run.toIndex, type, view);
    if (!status.ok()) {
        m_summary->setText(status.message);
        m_table->setRowCount(0);
        m_inventory->setEnabled(false);
        return;
    }
    SeatInventoryDialog dialog(m_controller, view, this);
    dialog.exec();
}

void TrainSearchDialog::displayRow(int row, const TrainSearchResult &result)
{
    const auto timeText = [this,&result](const QDateTime &time) {
        if (m_passenger && !time.time().second() && !time.time().msec())
            return time.toString(time.date()==result.departureTime.date() ? "HH:mm" : "MM-dd HH:mm");
        return time.toString(time.time().second() || time.time().msec()
                                 ? "yyyy-MM-dd HH:mm:ss" : "yyyy-MM-dd HH:mm");
    };
    const QString fare = ticket::money(result.totalFare);
    QString remaining = QString("%1 张").arg(result.availableSeatCount);
    if (!result.satisfiesPassengerCount)
        remaining += result.availableSeatCount ? " · 不足" : " · 售罄";
    const QStringList values{result.trainNumber, result.fromStation + " → " + result.toStation,
                             timeText(result.departureTime), timeText(result.arrivalTime),
                             QString::number(result.durationMinutes, 'g', 8) + " 分钟", fare, remaining};
    for (int column = 0; column < values.size(); ++column) {
        auto *cell = new QTableWidgetItem(values[column]);
        cell->setTextAlignment(Qt::AlignCenter);
        cell->setToolTip(m_passenger ? values[column] : values[column] + "\n" + result.runID);
        if (column == 0 || column == 5)
            cell->setForeground(QColor(tokens::cyan));
        if (column == 6)
            cell->setForeground(QColor(result.satisfiesPassengerCount ? tokens::success : tokens::warning));
        m_table->setItem(row, column, cell);
    }
}

} // namespace rail::ui
