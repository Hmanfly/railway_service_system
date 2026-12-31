// 订单查询和分段时间线。筛选和排序由购票服务完成，展示成交时保存的每段单价。
#include "ui/dialogs/OrdersDialog.h"
#include "infrastructure/ApplicationController.h"
#include "TicketText.h"
#include "ui/dialogs/ChangeDialog.h"
#include "ui/dialogs/ChangeHistoryDialog.h"
#include "ui/dialogs/TransferSearchDialog.h"
#include "ui/Theme.h"
#include "ui/dialogs/RefundDialog.h"
#include <QTimer>
#include <QUuid>
#include <QComboBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QTableWidget>
#include <QVBoxLayout>

namespace rail::ui {
namespace {
QString maskedPhone(const Order &order)
{
    return order.phoneNumber.left(3) + " **** " + order.phoneNumber.right(4);
}

QLabel *detail(const QString &value, const char *role = "secondary")
{
    auto *label = theme::label(value, role);
    label->setWordWrap(true);
    label->setTextInteractionFlags(Qt::TextSelectableByKeyboard | Qt::TextSelectableByMouse);
    return label;
}
} // namespace

OrdersDialog::OrdersDialog(ApplicationController &controller, QWidget *parent,
                           std::optional<PassengerLookup> passenger)
    : QDialog(parent), m_passenger(std::move(passenger)), m_controller(controller), m_service(controller.bookings()),
      m_refund(new QPushButton("申请整单退票")), m_reason(theme::label({}, "caption")),
      m_expiry(new QTimer(this)), m_keyword(new QLineEdit),
      m_filter(new QComboBox), m_sort(new QComboBox), m_list(new QTableWidget(0, 5)),
      m_details(new QScrollArea), m_summary(theme::label({}, "secondary"))
{
    setObjectName("ordersDialog");
    setWindowTitle(controller.isDemo() ? "模拟订单 · 课程设计测试数据" : (m_passenger ? "我的订单" : "全部订单"));
    resize(1110, 680);
    setMinimumSize(960, 570);
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 20, 24, 20);
    root->setSpacing(tokens::gap);
    auto *heading = new QHBoxLayout;
    heading->addWidget(theme::badge("orders", tokens::cyan, 40));
    heading->addWidget(theme::label(controller.isDemo() ? "模拟订单" : (m_passenger ? "我的订单" : "全部订单"), "heading"));
    heading->addStretch();
    heading->addWidget(theme::label(controller.isDemo() ? "课程设计测试数据  ·  仅本次演示" : (m_passenger ? "仅显示匹配的记录" : "本地订单记录"), "chip"));
    root->addLayout(heading);
    m_keyword->setObjectName("orderKeyword");
    m_keyword->setProperty("role", "ticketInput");
    m_keyword->setPlaceholderText("完整订单号或联系手机号");
    m_keyword->setClearButtonEnabled(true);
    m_filter->setObjectName("orderStatusFilter");
    m_filter->addItem("全部状态", -1);
    for (auto status : {OrderStatus::ACTIVE, OrderStatus::REFUNDED, OrderStatus::CANCELLED})
        m_filter->addItem(ticket::status(status), int(status));
    m_sort->setObjectName("orderSort");
    m_sort->addItems({"创建时间 · 最新优先", "创建时间 · 最早优先"});
    auto *search = new QPushButton("查询订单");
    search->setProperty("role", "primary");
    search->setObjectName("findOrders");
    search->setDefault(true);
    auto *all = new QPushButton("查看全部");
    all->setObjectName("allOrders");
    all->setProperty("role", "outline");
    auto *controls = new QHBoxLayout;
    controls->addWidget(m_keyword, 1);
    controls->addWidget(m_filter);
    controls->addWidget(m_sort);
    controls->addWidget(search);
    controls->addWidget(all);
    root->addLayout(controls);
    if (m_passenger) {
        m_keyword->hide();
        search->hide();
        all->hide();
        search->setDefault(false);
        controls->addStretch();
    }

    setupResults(root);
    m_expiry->setSingleShot(true);
    connect(m_expiry, &QTimer::timeout, this, &OrdersDialog::updateRefundAction);
    connect(&controller, &ApplicationController::recordsChanged,this,[this]{if (m_displayRevision!=m_controller.revision()) refresh();});
    connect(&controller, &ApplicationController::plansChanged,this,[this]{
        refresh();
    });
    connect(&controller, &ApplicationController::waitlistChanged, this, &OrdersDialog::refresh);
    connect(m_refund, &QPushButton::clicked, this, &OrdersDialog::showRefund);
    connect(search, &QPushButton::clicked, this, &OrdersDialog::refresh);
    connect(m_filter, &QComboBox::currentIndexChanged, this, &OrdersDialog::refresh);
    connect(m_sort, &QComboBox::currentIndexChanged, this, &OrdersDialog::refresh);
    connect(m_list, &QTableWidget::currentCellChanged, this, &OrdersDialog::showDetails);
    connect(all, &QPushButton::clicked, this, [this] {
        m_keyword->clear();
        m_filter->setCurrentIndex(0);
        refresh();
    });
    refresh();
}

void OrdersDialog::setupResults(QVBoxLayout *root)
{
    m_list->setObjectName("orderResults");
    m_list->setHorizontalHeaderLabels({"订单号 / 联系手机", "乘车日期 / 行程", "票数", "金额", "状态"});
    m_list->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_list->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_list->horizontalHeader()->setMinimumSectionSize(60);
    m_list->verticalHeader()->hide();
    m_list->verticalHeader()->setDefaultSectionSize(64);
    m_list->setShowGrid(false);
    m_list->setAlternatingRowColors(true);
    m_list->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_list->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_details->setObjectName("orderDetails");
    m_details->setWidgetResizable(true);
    m_details->setFrameShape(QFrame::NoFrame);
    auto *columns = new QHBoxLayout;
    columns->setSpacing(tokens::gap);
    columns->addWidget(m_list, 5);
    columns->addWidget(m_details, 3);
    root->addLayout(columns, 1);
    auto *actions=new QHBoxLayout;
    m_changeReason=detail({},"caption");
    m_changeReason->setObjectName("changeReason");
    m_change=new QPushButton("整单改签");
    m_change->setObjectName("requestChange");
    m_change->setProperty("role","primary");
    m_history=new QPushButton("改签历史");
    m_history->setObjectName("changeHistory");
    m_history->setProperty("role","outline");
    actions->addWidget(m_changeReason,1);
    actions->addWidget(m_history);
    actions->addWidget(m_change);
    root->addLayout(actions);
    connect(m_change,&QPushButton::clicked,this,&OrdersDialog::showChange);
    connect(m_history,&QPushButton::clicked,this,&OrdersDialog::showHistory);
    auto *bottom = new QHBoxLayout;
    m_summary->setObjectName("ordersSummary");
    bottom->addWidget(m_summary, 1);
    auto *close = new QPushButton("关闭");
    close->setProperty("role", "outline");
    m_refund->setObjectName("requestRefund");
    m_refund->setProperty("role", "outline");
    m_reason->setObjectName("refundReason");
    m_reason->setMinimumWidth(226);
    m_reason->setWordWrap(true);
    bottom->addWidget(m_reason);
    bottom->addWidget(m_refund);
    bottom->addWidget(close);
    root->addLayout(bottom);
    connect(close, &QPushButton::clicked, this, &QDialog::accept);

}

void OrdersDialog::selectOrder(const QString &id)
{
    if (!m_passenger) m_keyword->setText(id);
    refresh();
    for (int i=0; i<m_results.size(); ++i)
        if (m_results.at(i).orderID == id) m_list->selectRow(i);
}

void OrdersDialog::refresh()
{
    m_displayRevision=m_controller.revision();
    m_list->setRowCount(0);
    m_results.clear();
    if (auto status = m_service.availability(); !status.ok()) {
        m_summary->setText(status.message);
        showDetails();
        return;
    }
    std::optional<OrderStatus> filter;
    if (m_filter->currentIndex() > 0)
        filter = OrderStatus(m_filter->currentData().toInt());
    // 权限范围在构造时确定，状态切换、退改签返回和外部刷新均不能清空该范围。
    if (m_passenger) {
        if (m_passenger->valid()) {
            const auto orders = m_service.getBookingHistory(m_passenger->phone, filter, m_sort->currentIndex()==0);
            for (const auto &order : orders)
                if (m_passenger->matches(order)) m_results.append(order);
        }
    } else {
        m_results = m_service.getBookingHistory(m_keyword->text(), filter, m_sort->currentIndex() == 0);
    }
    m_list->setRowCount(int(m_results.size()));
    for (int i = 0; i < m_results.size(); ++i) {
        const auto &order = m_results.at(i);
        const auto start = m_service.describe(order.legs.first()).from;
        const auto end = m_service.describe(order.legs.last()).to;
        const auto route = start.departureTime.toString("yyyy-MM-dd") + "\n" + start.stationName + " → " + end.stationName;
        const QStringList values{order.orderID + "\n" + maskedPhone(order), route, QString::number(order.ticketCount),
                                 ticket::money(order.totalAmount), ticket::status(order.status)};
        for (int column = 0; column < values.size(); ++column) {
            auto *cell = new QTableWidgetItem(values.at(column));
            cell->setToolTip(values.at(column) + "\n创建时间  " + order.createTime.toString(Qt::ISODate));
            cell->setTextAlignment(Qt::AlignCenter);
            if (column == 4)
                cell->setForeground(QColor(occupiesInventory(order.status) ? tokens::success : tokens::secondary));
            m_list->setItem(i, column, cell);
        }
    }
    m_summary->setText(m_results.isEmpty() ? "没有符合条件的订单"
                                           : QString("共 %1 笔订单    ·    选择订单查看完整行程").arg(m_results.size()));
    if (!m_results.isEmpty())
        m_list->selectRow(0);
    else
        showDetails();
}

QWidget *OrdersDialog::legCard(const Order &order, int index) const
{
    const auto &leg = order.legs.at(index);
    const auto view = m_service.describe(leg);
    auto *card = new QFrame;
    card->setObjectName("orderLeg");
    card->setProperty("role", "card");
    auto *lines = new QVBoxLayout(card);
    lines->setContentsMargins(14, 14, 14, 14);
    lines->setSpacing(5);
    lines->addWidget(detail(QString("第 %1 段   ·   %2   ·   %3").arg(index + 1).arg(view.number, ticket::type(leg.seatClass)), "current"));
    lines->addWidget(detail("●  " + view.from.departureTime.toString("MM-dd  HH:mm") + "    " + view.from.stationName, "metric"));
    lines->addWidget(detail("│   单人票价  " + ticket::money(leg.farePerTicket), "caption"));
    lines->addWidget(detail("●  " + view.to.arrivalTime.toString("MM-dd  HH:mm") + "    " + view.to.stationName, "metric"));
    for (int i = 0; i < view.seats.size(); ++i) {
        const auto &seat = view.seats.at(i);
        lines->addWidget(detail(order.passengerNames.at(i) + "   ·   " + QString::number(seat.carriage)
            + " 车   " + leg.seatIDs.at(i) + "   " + ticket::position(seat.position)));
    }
    return card;
}

void OrdersDialog::showDetails()
{
    const int index = m_list->currentRow();
    auto *pane = new QWidget;
    auto *layout = new QVBoxLayout(pane);
    layout->setContentsMargins(4, 0, 6, 0);
    layout->setSpacing(tokens::small);
    if (index >= 0 && index < m_results.size()) {
        const auto &order = m_results.at(index);
        auto *id = detail(order.orderID, "metric");
        id->setObjectName("detailOrderID");
        layout->addWidget(id);
        layout->addWidget(detail(ticket::status(order.status) + "    ·    " + maskedPhone(order)));
        addTimeline(layout, order);
        bool fulfilled=false;
        for (const auto &wait:m_controller.waitlist().findByPhone(order.phoneNumber))
            if (wait.fulfilledOrderID==order.orderID) { fulfilled=true; break; }
        const auto start=m_service.describe(order.legs.first()).from.departureTime;
        const auto end=m_service.describe(order.legs.last()).to.arrivalTime;
        auto *origin=detail(QString(fulfilled?"候补兑现":"直接购票")+"    ·    全程 "+ticket::elapsed(start.msecsTo(end)),"current");
        origin->setObjectName("orderSource");
        layout->addWidget(origin);
        for (int i = 0; i < order.legs.size(); ++i) {
            if (i) {
                const auto arrive=m_service.describe(order.legs.at(i-1)).to.arrivalTime;
                const auto next=m_service.describe(order.legs.at(i)).from;
                layout->addWidget(detail(next.stationName+"    换乘等待 "+ticket::elapsed(arrive.msecsTo(next.departureTime)),"caption"));
            }
            layout->addWidget(legCard(order, i));
        }
    } else {
        layout->addWidget(detail("暂无订单详情", "caption"));
    }
    layout->addStretch();
    m_details->setWidget(pane);
    updateRefundAction();
}

void OrdersDialog::addTimeline(QVBoxLayout *layout, const Order &order) const
{
    layout->addWidget(detail("●  购票成交    " + order.createTime.toString("yyyy-MM-dd HH:mm:ss"), "caption"));
    const auto &history=order.changeHistory;
    layout->addWidget(detail("原成交额    " + ticket::money(history.isEmpty()?order.totalAmount:history.first().previousAmount), "ticketPrice"));
    if (!history.isEmpty())
        layout->addWidget(detail(QString("●  已改签 %1 次    当前票款  %2").arg(history.size()).arg(ticket::money(order.totalAmount)),"current"));
    if (order.refund) {
        const auto &record = *order.refund;
        layout->addWidget(detail("●  整单退票    " + record.refundTime.toString("yyyy-MM-dd HH:mm:ss"), "caption"));
        layout->addWidget(detail("模拟退款    " + ticket::money(record.refundAmount), "released"));
        auto *id = detail("退票编号    " + record.refundID, "caption");
        id->setObjectName("historyRefundID");
        layout->addWidget(id);
    } else if (order.legacyRefund) {
        layout->addWidget(detail("●  已退票    旧版记录未保存退款明细", "caption"));
    } else if (order.status == OrderStatus::CANCELLED) {
        layout->addWidget(detail("●  已取消    " + order.updatedAt.toString("yyyy-MM-dd HH:mm:ss"), "caption"));
    }
}

void OrdersDialog::updateRefundAction()
{
    m_expiry->stop();
    m_change->setEnabled(false);
    m_history->setEnabled(false);
    if (m_passenger) m_history->hide();
    m_changeReason->clear();
    m_refund->setEnabled(false);
    m_reason->clear();
    const int row = m_list->currentRow();
    if (row < 0 || row >= m_results.size()) return;
    const auto &order = m_results.at(row);
    QDateTime cutoff;
    const auto allowed=m_controller.changes().eligibility(order.orderID,cutoff);
    m_change->setEnabled(!m_changing && allowed.ok());
    m_history->setEnabled(!order.changeHistory.isEmpty());
    if (m_passenger) m_history->setVisible(!order.changeHistory.isEmpty());
    m_changeReason->setText(m_changing?"改签处理中":allowed.ok()
        ?"改签截止  "+cutoff.toString("yyyy-MM-dd HH:mm:ss")+"    ·    全员改签，可更换起终站"
        :"无法改签    "+allowed.message);
    RefundPreview preview;
    const auto key = QUuid::createUuid().toString(QUuid::Id128);
    const auto status = m_controller.refunds().previewRefund({order.orderID, order.phoneNumber, key}, preview);
    m_refund->setEnabled(status.ok());
    m_reason->setText(status.ok() ? "首段发车前可整单退票" : status.message);
    if (status.ok()) {
        // 倒计时只提醒服务重新核验。每次实际提交仍在锁内读取时钟。
        auto delay=qMin<qint64>(preview.msecsUntilDeparture,3600000);
        if (allowed.ok()) delay=qMin(delay,m_controller.now().msecsTo(cutoff));
        m_expiry->start(int(qMax<qint64>(1,delay)));
    }
}

void OrdersDialog::showChange()
{
    if (!m_change->isEnabled() || m_list->currentRow()<0) return;
    const auto order=m_results.at(m_list->currentRow());
    m_changing=true;
    updateRefundAction();
    const auto start=m_service.describe(order.legs.first()).from;
    const auto end=m_service.describe(order.legs.last()).to;
    TrainSearchQuery initial{start.stationName,end.stationName,start.departureTime.date(),
                             order.legs.first().seatClass,order.ticketCount};
    TransferSearchDialog search(m_controller,this,initial);
    search.selectForChange(m_controller,order.orderID);
    if (search.exec()==QDialog::Accepted && search.choice())
        ChangeDialog(m_controller,order,*search.choice(),this).exec();
    m_changing=false;
    selectOrder(order.orderID);
}

void OrdersDialog::showHistory()
{
    if (m_list->currentRow()<0) return;
    const auto order=m_results.at(m_list->currentRow());
    ChangeHistoryDialog(order,this).exec();
}

void OrdersDialog::showRefund()
{
    const int row = m_list->currentRow();
    if (row < 0 || row >= m_results.size()) return;
    const auto id = m_results.at(row).orderID;
    RefundDialog dialog(m_controller, id, this, m_passenger.has_value());
    dialog.exec();
    refresh(); // 即使直接关闭凭证，已完成的交易也必须显示。
    for (int i = 0; i < m_results.size(); ++i) {
        if (m_results.at(i).orderID == id) {
            m_list->selectRow(i);
            break;
        }
    }
}
} // namespace rail::ui
