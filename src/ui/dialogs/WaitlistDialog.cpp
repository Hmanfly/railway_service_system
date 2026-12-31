// 队列快照、失败原因与成功凭证均来自已发布的业务状态。用户只能核验取消，不能手动出票。
#include "ui/dialogs/WaitlistDialog.h"
#include "ui/dialogs/OperationLogsDialog.h"
#include "ui/dialogs/OrdersDialog.h"
#include "ui/widgets/WaitQueueStrip.h"
#include "infrastructure/ApplicationController.h"
#include "ui/Theme.h"
#include "TicketText.h"
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QTableWidget>
#include <QVBoxLayout>

namespace rail::ui {
namespace {
QString timeText(const QDateTime &t) { return t.toString("MM-dd HH:mm:ss"); }
QString duration(qint64 seconds)
{
    const auto n = qMax<qint64>(0, seconds);
    return QString("%1:%2:%3").arg(n / 3600, 2, 10, QChar('0')).arg(n / 60 % 60, 2, 10, QChar('0'))
                               .arg(n % 60, 2, 10, QChar('0'));
}
QString status(const WaitOrder &w)
{
    switch (w.status) {
    case WaitStatus::FULFILLED: return "已兑现";
    case WaitStatus::WAITING: return "候补中";
    case WaitStatus::EXPIRED: return "已过期";
    case WaitStatus::CANCELLED: return "已取消";
    case WaitStatus::FAILED: return "已失败";
    }
    return {};
}
const char *color(const WaitOrder &w, qint64 seconds)
{
    if (w.status == WaitStatus::FULFILLED) return tokens::success;
    if (w.status == WaitStatus::FAILED) return tokens::error;
    if (w.status == WaitStatus::WAITING) return seconds <= 300 ? tokens::warning : tokens::cyan;
    return tokens::secondary;
}
QString preference(const SeatPreference &p)
{
    QString text = ticket::type(p.seatClass);
    text += p.seatPosition ? " · " + ticket::position(*p.seatPosition) : " · 位置不限";
    if (p.preferredCarriage) text += QString(" · %1 车").arg(*p.preferredCarriage);
    return text + (p.allowFallback ? " · 可放宽" : " · 不放宽");
}
QLabel *line(QVBoxLayout *layout, const QString &text, const char *role = "secondary")
{
    auto *label = theme::label(text, role);
    label->setWordWrap(true);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    layout->addWidget(label);
    return label;
}
} // namespace

WaitlistDialog::WaitlistDialog(ApplicationController &app, QWidget *parent, const QString &focus,
                           std::optional<PassengerLookup> passenger)
    : QDialog(parent), m_passenger(std::move(passenger)), m_app(app), m_strip(new WaitQueueStrip(this)), m_table(new QTableWidget(0, 3)),
      m_scroll(new QScrollArea), m_summary(theme::label({}, "current")), m_trace(theme::label({}, "secondary")),
      m_phone(new QLineEdit), m_cancel(new QPushButton("取消候补")), m_view(new QPushButton("查看正式订单"))
{
    setWindowTitle(app.isDemo() ? "候补管理 · 课程设计测试数据" : "候补管理");
    resize(1130, 700);
    setMinimumSize(920, 560);
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 18, 24, 18);
    root->setSpacing(12);
    auto *head = new QHBoxLayout;
    head->addWidget(theme::badge("wait", tokens::cyan, 40));
    head->addWidget(theme::label(m_passenger ? "我的候补" : "候补中心", "heading"));
    head->addWidget(m_summary);
    head->addStretch();
    head->addWidget(theme::label(app.isDemo() ? "课程设计测试数据  ·  模拟时钟" : "本地自动模拟出票", "chip"));
    auto *logs = new QPushButton("操作日志");
    logs->setObjectName("waitLogs");
    if (app.isDemo()) {
        auto *load = new QPushButton("从演示文件恢复");
        load->setObjectName("reloadDemo");
        head->addWidget(load);
        connect(load, &QPushButton::clicked, this, [this] {
            auto result = m_app.reloadTrains();
            if (result.ok()) result = m_app.processWaitlist(true);
            refresh();
            m_trace->setText(result.ok() ? "已从本次演示的临时文件重新加载，启动扫描已完成。" : result.message);
        });
    }
    head->addWidget(logs);
    if (m_passenger) logs->hide();
    root->addLayout(head);
    setupQueue(root);
    auto *bottom = new QHBoxLayout;
    auto *back = new QPushButton("返回");
    bottom->addWidget(back);
    bottom->addStretch();
    m_phone->setObjectName("cancelPhone");
    m_phone->setProperty("role", "ticketInput");
    m_phone->setPlaceholderText("输入原联系手机号核验取消");

    m_phone->setMinimumWidth(250);
    m_cancel->setObjectName("cancelWait");
    m_view->setObjectName("viewFulfilled");
    m_view->setProperty("role", "primary");
    bottom->addWidget(m_phone);
    bottom->addWidget(m_cancel);
    bottom->addWidget(m_view);
    root->addLayout(bottom);
    connect(back, &QPushButton::clicked, this, &QDialog::accept);
    connect(m_table, &QTableWidget::currentCellChanged, this, &WaitlistDialog::details);
    connect(m_cancel, &QPushButton::clicked, this, &WaitlistDialog::cancel);
    connect(m_view, &QPushButton::clicked, this, &WaitlistDialog::viewOrder);
    if (!m_passenger) connect(logs, &QPushButton::clicked, this, [this] { OperationLogsDialog(m_app, this).exec(); });
    connect(&app, &ApplicationController::recordsChanged,this,[this]{if (m_displayRevision!=m_app.revision()) refresh(m_selected);});
    connect(&app, &ApplicationController::plansChanged,this,[this]{
        refresh(m_selected);
    });
    connect(&app, &ApplicationController::waitlistChanged, this, [this] { refresh(); });
    connect(&app, &ApplicationController::releaseCommitted, this, [this] { refresh(); });
    connect(m_strip, &WaitQueueStrip::stepChanged, this, &WaitlistDialog::showScan);
    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &WaitlistDialog::tick);
    timer->start(1000);
    refresh(focus);
}

void WaitlistDialog::setupQueue(QVBoxLayout *root)
{
    if (m_passenger) m_strip->hide();
    else {
        root->addWidget(m_strip);
        root->addWidget(theme::label("按原提交序号依次尝试。整单暂时无法满足时保留原序号，后续可满足的申请可以越过。", "caption"));
    }
    m_trace->setObjectName("scanTrace");
    m_trace->setWordWrap(true);
    m_trace->setMaximumHeight(60);
    root->addWidget(m_trace);
    m_table->setObjectName("waitRows");
    m_table->setHorizontalHeaderLabels({"序号 / 候补编号", "提交 / 人数", "状态 / 剩余"});
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->verticalHeader()->hide();
    m_table->verticalHeader()->setDefaultSectionSize(72);
    m_table->setAlternatingRowColors(true);
    m_table->setShowGrid(false);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setWidgetResizable(true);
    auto *columns = new QHBoxLayout;
    columns->setSpacing(16);
    columns->addWidget(m_table, 11);
    columns->addWidget(m_scroll, 10);
    root->addLayout(columns, 1);
}

void WaitlistDialog::showScan(const QString &step)
{
    const auto &report = m_app.lastScan();
    QString text = "等待库存释放  ·  每 5 秒检查一次截止时间和待处理事件";
    if (!m_app.schedulerStatus().ok()) text = "候补调度暂停  ·  " + m_app.schedulerStatus().message;
    else if (m_app.pendingCount()) text = QString("待处理  ·  %1 笔退票已释放座位，等待自动扫描").arg(m_app.pendingCount());
    else if (!step.isEmpty()) text = step;
    else if (report.revision) {
        int issued = 0;
        for (const auto &a : report.attempts) if (!a.orderID.isEmpty()) ++issued;
        text = QString("修订 %1    /    已处理 %2 个事件    ·    尝试 %3 笔    ·    兑现 %4 笔    ·    到期 %5 笔")
                   .arg(report.revision).arg(report.events.size()).arg(report.attempts.size()).arg(issued).arg(report.expired.size());
        if (issued) text += "    /    选择已兑现记录查看凭证";
    }
    m_trace->setText(text);
    m_trace->setToolTip(text);
}

void WaitlistDialog::refresh(const QString &focus)
{
    m_displayRevision=m_app.revision();
    auto service = m_app.waitlist();
    auto selected = focus.isEmpty() ? m_selected : focus;
    if (m_passenger) {
        m_rows.clear();
        for (const auto &w : service.findByPhone(m_passenger->phone))
            if (m_passenger->matches(w)) m_rows.append(w);
        m_summary->setText(QString("%1 笔").arg(m_rows.size()));
    } else {
        const auto active = service.getWaitingList();
        m_rows = active + service.history();
        m_summary->setText(QString("   %1 笔排队   /   %2 笔历史").arg(active.size()).arg(m_rows.size() - active.size()));
        const auto &scan = m_app.lastScan();
        const bool fresh = scan.revision > m_played;
        m_strip->display(active, scan, fresh && m_app.settings().animationEnabled, m_app.pendingCount());
        m_played = scan.revision;
        if (fresh && focus.isEmpty())
            for (const auto &a : scan.attempts)
                if (!a.orderID.isEmpty()) { selected = a.waitID; break; }
    }
    int current = 0;
    {
        QSignalBlocker guard(m_table);
        m_table->setRowCount(0);
        m_table->setRowCount(int(m_rows.size()));
        for (int i = 0; i < m_rows.size(); ++i) {
            const auto &w = m_rows.at(i);
            if (w.waitID == selected) current = i;
            const QStringList cells{QString("#%1     %2\n%3").arg(w.sequenceNumber).arg(w.trainNumbers.join(" / "), w.waitID),
                timeText(w.createTime) + QString("\n%1 人 · ").arg(w.ticketCount) + ticket::type(w.seatPreference.seatClass), status(w)};
            for (int c = 0; c < cells.size(); ++c) {
                auto *cell = new QTableWidgetItem(cells.at(c));
                cell->setToolTip(cells.at(c));
                m_table->setItem(i, c, cell);
            }
        }
        if (!m_rows.isEmpty()) m_table->selectRow(current);
    }
    details();
}

void WaitlistDialog::tick()
{
    const auto now = m_app.now();
    for (int i = 0; i < m_rows.size(); ++i) {
        const auto &w = m_rows.at(i);
        const auto left = now.secsTo(w.deadline);
        auto *cell = m_table->item(i, 2);
        QString text = status(w);
        if (w.status == WaitStatus::WAITING)
            text += left > 0 ? "\n" + duration(left) : "\n等待核验";
        cell->setText(text);
        cell->setForeground(QColor(color(w, left)));
    }
    const int i = m_table->currentRow();
    if (!m_timer || i < 0) return;
    const auto &w = m_rows.at(i);
    const bool waiting = w.status == WaitStatus::WAITING;
    const auto until = qMin(waiting ? now : w.updatedAt, w.deadline);
    m_timer->setText("总期限 " + duration(w.createTime.secsTo(w.deadline)) + "    已等 " + duration(w.createTime.secsTo(until))
        + "    剩余 " + (waiting ? duration(now.secsTo(w.deadline)) : QString("已结束")));
}

void WaitlistDialog::details()
{
    m_phone->clear();
    m_timer = nullptr;
    auto *card = new QFrame;
    card->setObjectName("waitCard");
    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(20, 18, 20, 18);
    layout->setSpacing(12);
    m_scroll->setWidget(card);
    const int index = m_table->currentRow();
    const bool has = index >= 0 && index < m_rows.size();
    const bool waiting = has && m_rows.at(index).status == WaitStatus::WAITING;
    m_phone->setVisible(waiting);
    m_cancel->setVisible(waiting);
    m_view->setVisible(has && m_rows.at(index).status == WaitStatus::FULFILLED);
    if (!has) { line(layout, "没有匹配的候补。查票时勾选含候补选项即可申请。"); return; }
    const auto &w = m_rows.at(index);
    m_selected = w.waitID;
    auto order = m_app.bookings().findBooking(w.fulfilledOrderID);
    if (m_passenger && order && order->phoneNumber != m_passenger->phone) order.reset();
    if (order) {
        line(layout, "电子候补兑现凭证     ·     " + ticket::money(order->totalAmount), "receipt")->setObjectName("waitReceipt");
        line(layout, "正式订单    " + order->orderID, "current");
        line(layout, "兑现    " + timeText(w.updatedAt) + "     /     现为" + ticket::status(order->status));
    } else {
        line(layout, status(w) + QString("    /    #%1").arg(w.sequenceNumber),
             waiting ? "ticketPrice" : w.status == WaitStatus::FAILED ? "ticketError" : "heading");
    }
    line(layout, "候补    " + w.waitID + QString("    ·    %1 人").arg(w.ticketCount));
    line(layout, w.passengerNames.join("、") + "    /    " + w.phoneNumber.left(3) + " **** " + w.phoneNumber.right(4), "metric");
    if (waiting) line(layout,"等待全部行程满足条件，有票段尚未预留。","pending");
    for (int i = 0; i < w.expectedLegCount; ++i) {
        const auto &e = w.requestedLegs.at(i);
        line(layout, w.trainNumbers.at(i) + "    " + e.fromStation + "  →  " + e.toStation + "    " + ticket::money(e.fare) + " / 人", "metric");
        line(layout, timeText(e.departureTime) + "  →  " + timeText(e.arrivalTime) + "\n" + preference(w.preferenceAt(i)));
        if (waiting) {
            SeatInventoryView view;
            const auto p=w.preferenceAt(i);
            const auto status=m_app.inventory(e.trainRunID,e.fromIndex,e.toIndex,p.seatClass,view);
            SeatAllocationPlan candidate;
            const BookingLeg leg{e.trainRunID,e.fromIndex,e.toIndex,e.departureTime.date(),p};
            const auto allocation=m_app.bookings().previewSeats(leg,w.ticketCount,candidate);
            const auto text=!status.ok()?status.message:view.availableSeatCount<w.ticketCount ? QString("余票不足") :
                allocation.ok()?QString("库存充足"):allocation.message;
            line(layout,QString("第 %1 段    %2").arg(i+1).arg(text),allocation.ok()?"current":"pending")
                ->setObjectName(QString("waitProgress%1").arg(i));
        }
        if (order && order->changeHistory.isEmpty() && i < order->legs.size()) line(layout, "已生成正式订单    ·    实配座位    " + order->legs.at(i).seatIDs.join("   "), "current")->setObjectName("assignedSeats");
    }
    line(layout, "候补截止    " + timeText(w.deadline) + "    /    发车截止    "
         + timeText(w.requestedLegs.first().departureTime.addSecs(-60LL * w.departureCutoffMinutes)), "caption");
    if (m_passenger && !waiting) { layout->addStretch(); return; }
    m_timer = line(layout, {}, "caption");
    m_timer->setObjectName("waitClock");
    if (!m_passenger) line(layout, QString("尝试 %1 次   ·   跳过 %2 次   ·   ").arg(w.attemptCount).arg(w.bypassCount)
         + (w.lastAttemptAt.isValid() ? timeText(w.lastAttemptAt) : "尚未尝试"), "caption");
    if (!m_passenger && !w.lastFailureReason.isEmpty()) line(layout, w.lastFailureReason, "pending");
    if (!m_passenger) {
        for (const auto &a : m_app.lastScan().attempts)
            if (a.waitID == w.waitID) line(layout, a.steps.join("\n"), "caption");
    }
    layout->addStretch();
    tick();
}

void WaitlistDialog::cancel()
{
    if (m_passenger) {
        const auto wait = m_app.waitlist().findWaitOrder(m_selected);
        if (!wait || !m_passenger->matches(*wait)) return;
    }
    auto result = m_app.waitlist().cancelWaitOrder(m_selected, m_phone->text().trimmed());
    if (!result.ok()) { m_trace->setText(result.message); return; }
    refresh(m_selected);
    m_trace->setText("候补已取消，记录保留在历史中。");
}

void WaitlistDialog::viewOrder()
{
    const auto w = m_app.waitlist().findWaitOrder(m_selected);
    if (!w || w->fulfilledOrderID.isEmpty()) return;
    // 兑现凭证只能跳转到本次申请所关联的那一笔订单。
    if (m_passenger && !m_passenger->matches(*w)) return;
    std::optional<PassengerLookup> scope;
    if (m_passenger) scope = PassengerLookup{m_passenger->phone, w->fulfilledOrderID};
    OrdersDialog dialog(m_app, this, scope);
    dialog.selectOrder(w->fulfilledOrderID);
    dialog.exec();
    refresh(m_selected);
}
} // namespace rail::ui
