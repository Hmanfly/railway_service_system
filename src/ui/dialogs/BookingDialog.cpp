// 五步流程共用一张行程卡。确认前只展示报价，成功页只读取事务交付的正式订单。
#include "ui/dialogs/BookingDialog.h"
#include "infrastructure/ApplicationController.h"
#include "ui/Theme.h"
#include "ui/widgets/IntervalStrip.h"
#include "TicketText.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QStackedWidget>
#include <QStyle>
#include <QTableWidget>
#include <QUuid>
#include <utility>

namespace rail::ui {
namespace {
QLineEdit *field(const QString &name, const QString &hint)
{
    auto *input = new QLineEdit;
    input->setObjectName(name);
    input->setAccessibleName(hint);
    input->setProperty("role", "ticketInput");
    input->setPlaceholderText(hint);
    return input;
}

QLabel *centered(const QString &text, const char *role)
{
    auto *label = theme::label(text, role);
    label->setAlignment(Qt::AlignCenter);
    return label;
}
} // namespace

BookingDialog::BookingDialog(ApplicationController &controller, const TrainSearchResult &trip, int count,
                             const SeatInventoryView &inventory, QWidget *parent)
    : QDialog(parent), m_service(controller.bookings()), m_demo(controller.isDemo())
{
    m_request.legs.append({trip.runID, trip.fromIndex, trip.toIndex, trip.departureTime.date(), {}});
    m_request.legs[0].preference.seatClass = inventory.seatClass;
    m_request.passengerCount = count;
    m_request.idempotencyKey = QUuid::createUuid().toString(QUuid::WithoutBraces);
    setup(controller,&trip,&inventory);
}

void BookingDialog::setup(ApplicationController &app, const TrainSearchResult *trip, const SeatInventoryView *inventory)
{
    const int count=m_request.passengerCount;
    setObjectName("bookingDialog");
    setWindowTitle(m_demo ? "模拟购票 · 课程设计测试数据" : "确认购票");
    resize(900, 665);
    setMinimumSize(810, trip ? 615 : 540);
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(26, 20, 26, 20);
    root->setSpacing(tokens::medium);
    auto *heading = new QHBoxLayout;
    heading->addWidget(theme::badge("ticket", tokens::cyan, 38));
    m_title = theme::label({}, "heading");
    m_title->setObjectName("bookingTitle");
    heading->addWidget(m_title);
    heading->addStretch();
    // 经营演示与课程演示使用不同的业务日期，和成交时间共用控制器时钟。
    const auto context = m_demo
        ? QString("课程模拟  ·  %1 演示时钟  ·  退出后清除").arg(app.now().date().toString(Qt::ISODate))
        : app.isPractice() ? QStringLiteral("本地模拟购票，请使用虚构信息")
                           : QStringLiteral("本地订单  ·  不涉及支付");
    auto *session = theme::label(context, "chip");
    session->setObjectName("bookingContext");
    heading->addWidget(session);
    root->addLayout(heading);

    auto *progress = new QHBoxLayout;
    for (const QString name : {"确认行程", "乘客信息", "座位分配", "订单确认", "购票结果"}) {
        auto *label = centered(QString("0%1   ").arg(m_steps.size() + 1) + name, "bookingStep");
        m_steps.append(label);
        progress->addWidget(label, 1);
    }
    root->addLayout(progress);
    if (trip) root->addWidget(route(*trip, *inventory));
    m_error = theme::label({}, "ticketError");
    m_pages = new QStackedWidget;
    connect(m_pages,&QStackedWidget::currentChanged,this,[this,&app](int){
        if (isVisible()) theme::reveal(m_pages->currentWidget(),app.settings().animationEnabled);
    });
    if (trip) {
        m_pages->addWidget(preferences(*inventory));
        m_pages->addWidget(passengers(count));
        m_pages->addWidget(summary());
    } else {
        journeyPages(app);
    }
    root->addWidget(m_pages, 1);
    m_error->setObjectName("bookingError");
    m_error->setWordWrap(true);
    root->addWidget(m_error);

    auto *actions = new QHBoxLayout;
    m_amount = theme::label(QString("单人 %1    ×    %2 人").arg(ticket::money(trip ? trip->totalFare : m_request.selection->itinerary.totalFare)).arg(count), "ticketPrice");
    m_amount->setObjectName("bookingAmount");
    m_back = new QPushButton;
    m_back->setObjectName("bookingBack");
    m_next = new QPushButton;
    m_next->setObjectName("bookingNext");
    m_next->setProperty("role", "primary");
    for (auto *button : {m_back, m_next})
        button->setAutoDefault(false);
    actions->addWidget(m_amount);
    actions->addStretch();
    actions->addWidget(m_back);
    actions->addWidget(m_next);
    root->addLayout(actions);
    connect(m_back, &QPushButton::clicked, this, [this] {
        if (m_step == 0) reject();
        else showStep(m_step - 1);
    });
    connect(m_next, &QPushButton::clicked, this, &BookingDialog::next);
    showStep(0);
}

QWidget *BookingDialog::route(const TrainSearchResult &trip, const SeatInventoryView &inventory)
{
    auto *card = new QFrame;
    card->setObjectName("ticketCard");
    auto *layout = new QGridLayout(card);
    layout->setContentsMargins(24, 16, 24, 16);
    layout->setVerticalSpacing(3);
    const auto stop = [layout](int column, const QDateTime &time, const QString &station) {
        layout->addWidget(centered(time.toString("yyyy-MM-dd"), "caption"), 0, column);
        layout->addWidget(centered(time.toString(time.time().second() ? "HH:mm:ss" : "HH:mm"), "value"), 1, column);
        auto *name = centered(station, "metric");
        name->setToolTip(station);
        name->setWordWrap(true);
        layout->addWidget(name, 2, column);
    };
    stop(0, trip.departureTime, trip.fromStation);
    stop(2, trip.arrivalTime, trip.toStation);
    layout->addWidget(centered(trip.trainNumber, "ticketPrice"), 0, 1);
    auto *line = new QHBoxLayout;
    for (int i = 0; i < 2; ++i) {
        auto *rail = new QFrame;
        rail->setProperty("role", "rail");
        rail->setFixedHeight(2);
        line->addWidget(rail, 1);
        if (!i) line->addWidget(theme::badge("train", tokens::cyan, 34));
    }
    layout->addLayout(line, 1, 1);
    layout->addWidget(centered(QString::number(trip.durationMinutes, 'g', 6) + " 分钟", "secondary"), 2, 1);
    layout->setColumnStretch(0, 3);
    layout->setColumnStretch(1, 4);
    layout->setColumnStretch(2, 3);
    layout->setColumnStretch(3, 3);
    layout->addWidget(centered("乘车席别", "caption"), 0, 3);
    layout->addWidget(centered(ticket::type(inventory.seatClass), "heading"), 1, 3);
    m_remaining = centered(QString("区间余票 %1 张").arg(inventory.availableSeatCount), "current");
    layout->addWidget(m_remaining, 2, 3);
    return card;
}

QWidget *BookingDialog::preferences(const SeatInventoryView &inventory)
{
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 4, 0, 4);
    auto *strip = new IntervalStrip;
    strip->setInterval(inventory.stations, inventory.fromIndex, inventory.toIndex);
    layout->addWidget(strip);
    auto *inputs = new QGridLayout;
    m_position = new QComboBox;
    m_position->setObjectName("seatPreference");
    m_position->addItem("自动分配", -1);
    for (auto value : {SeatPosition::Window, SeatPosition::Aisle, SeatPosition::Middle})
        m_position->addItem(ticket::position(value), int(value));
    m_carriage = new QComboBox;
    m_carriage->setObjectName("carriagePreference");
    m_carriage->addItem("不限车厢", -1);
    for (const auto &row : inventory.rows) {
        if (m_carriage->findData(row.carriageNumber) < 0)
            m_carriage->addItem(QString("%1 车").arg(row.carriageNumber), row.carriageNumber);
    }
    inputs->addWidget(theme::label("座位偏好", "secondary"), 0, 0);
    inputs->addWidget(theme::label("车厢偏好", "secondary"), 0, 1);
    inputs->addWidget(m_position, 1, 0);
    inputs->addWidget(m_carriage, 1, 1);
    layout->addLayout(inputs);
    m_fallback = new QCheckBox("偏好无法全部满足时，允许在同一席别内调整位置或车厢");
    m_fallback->setObjectName("allowFallback");
    layout->addWidget(m_fallback);
    layout->addWidget(theme::label("同行乘客优先安排邻座。预览时不锁座，确认提交时会重新核验。", "caption"));
    return page;
}

QWidget *BookingDialog::passengers(int count)
{
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 4, 0, 4);
    auto *contact = new QHBoxLayout;
    contact->addWidget(theme::label("联系手机号", "metric"));
    m_phone = field("contactPhone", "11 位手机号码");
    connect(m_phone, &QLineEdit::textChanged, this, [this] { m_error->hide(); });
    contact->addWidget(m_phone);
    contact->addWidget(theme::label(m_demo ? "请使用虚构姓名和测试号码" : "凭手机号和乘客姓名查订单", "caption"));
    contact->addStretch();
    layout->addLayout(contact);
    auto *scroll = new QScrollArea;
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    auto *list = new QWidget;
    auto *rows = new QFormLayout(list);
    rows->setVerticalSpacing(tokens::medium);
    rows->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    for (int i = 1; i <= count; ++i) {
        auto *input = field(QString("passenger%1").arg(i), QString("第 %1 位乘客姓名").arg(i));
        connect(input, &QLineEdit::textChanged, this, [this] { m_error->hide(); });
        rows->addRow(QString("乘客 %1   ").arg(i, 2, 10, QChar('0')), input);
        m_names.append(input);
    }
    scroll->setWidget(list);
    layout->addWidget(scroll);
    return page;
}

QWidget *BookingDialog::summary()
{
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 2, 0, 0);
    m_receipt = theme::label({}, "receipt");
    m_receipt->setObjectName("orderReceipt");
    m_receipt->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    layout->addWidget(m_receipt);
    m_note = theme::label({}, "secondary");
    m_note->setWordWrap(true);
    layout->addWidget(m_note);
    m_seats = new QTableWidget(0, 5);
    m_seats->setObjectName("allocatedSeats");
    m_seats->setHorizontalHeaderLabels({"乘客", "车厢", "座位编号", "位置", "单人票价"});
    m_seats->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_seats->verticalHeader()->hide();
    m_seats->verticalHeader()->setDefaultSectionSize(42);
    m_seats->setShowGrid(false);
    m_seats->setAlternatingRowColors(true);
    m_seats->setSelectionMode(QAbstractItemView::NoSelection);
    m_seats->setEditTriggers(QAbstractItemView::NoEditTriggers);
    layout->addWidget(m_seats, 1);
    return page;
}

void BookingDialog::displaySeats(const OrderLeg &leg)
{
    const auto info = m_service.describe(leg);
    const auto &names = m_step == 4 ? m_ticket.passengerNames : m_request.passengerNames;
    m_seats->setRowCount(int(info.seats.size()));
    for (int i = 0; i < info.seats.size(); ++i) {
        const auto &seat = info.seats.at(i);
        const QStringList cells{names.at(i), QString("%1 车").arg(seat.carriage), leg.seatIDs.at(i),
                                ticket::position(seat.position), ticket::money(leg.farePerTicket)};
        for (int j = 0; j < cells.size(); ++j) {
            auto *cell = new QTableWidgetItem(cells.at(j));
            cell->setToolTip(cells.at(j));
            cell->setTextAlignment(Qt::AlignCenter);
            if (j == 2) cell->setForeground(QColor(tokens::cyan));
            m_seats->setItem(i, j, cell);
        }
    }
}

void BookingDialog::showStep(int step)
{
    m_step = step;
    m_error->hide();
    const QStringList titles{"确认乘车行程", "填写乘客信息", "核对座位分配", "确认订单",
                             m_demo ? "模拟购票成功" : "购票成功"};
    const QStringList actions{"填写乘客信息", "预览座位", "核对订单", m_demo ? "确认模拟购票" : "确认购票", "完成"};
    m_title->setText(titles.at(step));
    m_back->setVisible(step < 4);
    m_back->setText(step ? "上一步" : "取消");
    m_next->setText(actions.at(step));
    for (int i = 0; i < m_steps.size(); ++i) {
        auto *label = m_steps.at(i);
        label->setProperty("phase", i == step ? "current" : i < step ? "done" : "later");
        label->style()->polish(label);
    }
    if (m_picker) return showJourneyStep(step);
    m_pages->setCurrentIndex(qMin(step, 2));
    if (step == 1) m_phone->setFocus();
    if (step < 2) {
        if (!m_offer.legs.isEmpty())
            m_amount->setText(QString("单人 %1    ×    %2 人")
                              .arg(ticket::money(m_offer.legs.first().farePerTicket)).arg(m_request.passengerCount));
        return;
    }
    const bool issued = step == 4;
    m_receipt->setVisible(issued);
    m_amount->setText(QString("%1 人   ·   合计  %2").arg(m_request.passengerCount)
                      .arg(ticket::money(issued ? m_ticket.totalAmount : m_offer.totalAmount)));
    if (issued) {
        m_receipt->setText((m_demo ? "模拟订单号    " : "订单号    ") + m_ticket.orderID);
        m_remaining->setText("已出票");
        m_note->setText("已保存至" + QString(m_demo ? "本次演示的临时订单" : "本地订单")
                        + "    ·    " + m_ticket.createTime.toString("yyyy-MM-dd HH:mm:ss"));
    } else {
        m_note->setText(QString(step == 2 ? "座位预览    ·    " : "联系手机  " + m_request.phoneNumber + "    ·    ")
                        + m_offer.explanations.first());
    }
    displaySeats(issued ? m_ticket.legs.first() : m_offer.legs.first());
}

bool BookingDialog::preview()
{
    m_request.phoneNumber = m_phone->text().trimmed();
    m_request.passengerNames.clear();
    for (const auto *name : std::as_const(m_names))
        m_request.passengerNames.append(name->text().trimmed());
    auto &pref = m_request.legs[0].preference;
    pref.seatPosition.reset();
    pref.preferredCarriage.reset();
    if (m_position->currentIndex()) pref.seatPosition = SeatPosition(m_position->currentData().toInt());
    if (m_carriage->currentIndex()) pref.preferredCarriage = m_carriage->currentData().toInt();
    pref.allowFallback = m_fallback->isChecked();
    const auto result = m_service.previewBooking(m_request, m_offer);
    if (!result.ok()) {
        m_error->setText(result.message);
        m_error->show();
    }
    return result.ok();
}

bool BookingDialog::submit()
{
    m_next->setEnabled(false);
    const auto result = m_service.createBooking(m_request, m_ticket, &m_offer);
    m_next->setEnabled(true);
    if (!result.ok()) {
        if (m_picker) showStep(2);
        m_error->setText("未出票    ·    " + result.message);
        m_error->show();
    }
    return result.ok();
}

void BookingDialog::next()
{
    if (m_step == 4) {
        accept();
        return;
    }
    if (m_picker) {
        if (!prepareJourney()) return;
    } else if (m_step == 1 && !preview()) return;
    if (m_step == 3 && !submit()) return;
    showStep(m_step + 1);
}
} // namespace rail::ui
