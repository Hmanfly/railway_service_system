// 手动选择连续车次。任何影响报价的编辑均使确认失效，锁内仍会重新校验。
#include "ui/dialogs/WaitRequestDialog.h"
#include "infrastructure/ApplicationController.h"
#include "ui/Theme.h"
#include "TicketText.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDateEdit>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSpinBox>
#include <QTableWidget>
#include <QUuid>
#include <QVBoxLayout>

namespace rail::ui {
WaitRequestDialog::WaitRequestDialog(ApplicationController &app, const TransferRoute &route, QWidget *parent)
    : WaitRequestDialog(app,{},route.seatClass,route.passengerCount,parent,&route)
{
}

WaitRequestDialog::WaitRequestDialog(ApplicationController &app, const TrainSearchResult &first,
                                     SeatClass type, int count, QWidget *parent, const TransferRoute *route)
    : QDialog(parent), m_app(app), m_count(count), m_key(QUuid::createUuid().toString(QUuid::Id128)),
      m_rows(new QTableWidget(0, 5)), m_to(nullptr), m_class(nullptr), m_next(nullptr),
      m_date(nullptr), m_names(new QLineEdit), m_phone(new QLineEdit),
      m_message(theme::label({}, "secondary")), m_send(new QPushButton("核对候补"))
{
    setWindowTitle("提交候补 · " + QString(app.isDemo() ? "课程设计测试数据" : "本地模拟出票"));
    resize(988, 558);
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 22, 24, 22);
    root->setSpacing(14);
    root->addWidget(theme::label(QString("提交候补    /    %1 人").arg(count), "heading"));
    root->addWidget(theme::label("按原序号尝试，条件暂不满足可被越过。全部乘客、全部行程同时满足才自动模拟出票，无实际扣款。", "secondary"));
    m_rows->setObjectName("waitLegs");
    m_rows->setHorizontalHeaderLabels({"行程  /  实际上车时间", "席别与余票", "位置偏好", "车厢偏好", "放宽偏好"});
    m_rows->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_rows->verticalHeader()->hide();
    m_rows->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_rows->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_rows->horizontalHeader()->setMinimumSectionSize(110);
    m_rows->setShowGrid(false);
    m_rows->setMinimumHeight(126);
    root->addWidget(m_rows, 1);
    if (!route) setupContinuation(root);
    setupContacts(root);
    if (route) {
        // 保留原始查询快照，逐段编辑偏好时不允许拆分或替换其中一趟车。
        m_route=*route;
        for (int i=0;i<route->itinerary.legs.size();++i) {
            const auto &e=route->itinerary.legs.at(i);
            addLeg({e.trainRunID,route->trainNumbers.at(i),e.fromStation,e.toStation,e.fromIndex,e.toIndex,
                e.departureTime,e.arrivalTime,e.departureTime.secsTo(e.arrivalTime)/60.0,
                e.fare,route->itinerary.availableSeatsByLeg.at(i)},type);
        }
        m_rows->scrollToTop();
    } else addLeg(first, type);
    m_names->setFocus();
}

void WaitRequestDialog::setupContinuation(QVBoxLayout *root)
{
    m_to=new QComboBox;
    m_class=new QComboBox;
    m_next=new QComboBox;
    m_date=new QDateEdit;
    auto *append = new QHBoxLayout;
    append->addWidget(theme::label("手动续程至", "caption"));
    m_to->addItems(m_app.stationNames());
    m_to->setObjectName("continueTo");
    m_date->setCalendarPopup(true);
    m_date->setDisplayFormat("yyyy-MM-dd");
    m_class->addItems({"二等座","一等座","商务座"});
    auto *add = new QPushButton("添加此段");
    add->setObjectName("appendWaitLeg");
    auto *remove = new QPushButton("撤回末段");
    m_next->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    append->addWidget(m_to);
    append->addWidget(m_date);
    append->addWidget(m_class);
    append->addWidget(m_next, 1);
    append->addWidget(add);
    append->addWidget(remove);
    root->addLayout(append);
    connect(m_to, &QComboBox::currentIndexChanged, this, &WaitRequestDialog::options);
    connect(m_class, &QComboBox::currentIndexChanged, this, &WaitRequestDialog::options);
    connect(m_date, &QDateEdit::dateChanged, this, &WaitRequestDialog::options);
    connect(add, &QPushButton::clicked, this, [this] {
        if (m_next->currentIndex() >= 0) {
            const auto leg = m_choices.at(m_next->currentIndex());
            addLeg(leg, SeatClass(m_class->currentIndex()));
        }
    });
    connect(remove, &QPushButton::clicked, this, [this] {
        if (m_legs.size() <= 1) return;
        m_legs.removeLast();
        m_rows->removeRow(m_rows->rowCount() - 1);
        invalidate();
        options();
    });
    connect(m_next, &QComboBox::currentIndexChanged, add, [add](int i) { add->setEnabled(i >= 0); });
    add->setEnabled(false);
}

void WaitRequestDialog::setupContacts(QVBoxLayout *root)
{
    auto *contacts = new QHBoxLayout;
    m_names->setObjectName("waitNames");
    m_names->setPlaceholderText(QString("输入 %1 位乘客姓名，使用顿号分隔").arg(m_count));
    m_phone->setObjectName("waitPhone");
    m_phone->setPlaceholderText("11 位联系手机号");
    m_names->setProperty("role", "ticketInput");
    m_phone->setProperty("role", "ticketInput");
    contacts->addWidget(m_names, 2);
    contacts->addWidget(m_phone, 1);
    root->addLayout(contacts);
    m_message->setObjectName("waitQuote");
    m_message->setWordWrap(true);
    m_message->setMinimumHeight(50);
    root->addWidget(m_message);
    auto *actions = new QHBoxLayout;
    auto *close = new QPushButton("返回");
    actions->addWidget(close);
    if (m_app.isDemo() && m_count == 2) {
        for (int group : {0, 1}) {
            auto *sample = new QPushButton(QString("填入模拟乘客 %1 组").arg(group + 1));
            sample->setObjectName(QString("sample%1").arg(group + 1));
            actions->addWidget(sample);
            connect(sample, &QPushButton::clicked, this, [this, group] {
                const auto pair = m_app.demoPassengers(group);
                m_names->setText(pair.first.join("、"));
                m_phone->setText(pair.second);
            });
        }
    }
    actions->addStretch();
    m_send->setObjectName("submitWait");
    m_send->setProperty("role", "primary");
    m_send->setDefault(true);
    actions->addWidget(m_send);
    root->addLayout(actions);
    connect(close, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_send, &QPushButton::clicked, this, &WaitRequestDialog::submit);
    connect(m_names, &QLineEdit::textChanged, this, &WaitRequestDialog::invalidate);
    connect(m_phone, &QLineEdit::textChanged, this, &WaitRequestDialog::invalidate);
}

void WaitRequestDialog::addLeg(const TrainSearchResult &leg, SeatClass type)
{
    const int row = m_rows->rowCount();
    m_legs.append(leg);
    m_rows->insertRow(row);
    m_rows->setRowHeight(row, 60);
    auto *route = new QTableWidgetItem(leg.trainNumber + "   " + leg.fromStation + " → " + leg.toStation
                                       + "\n" + leg.departureTime.toString("yyyy-MM-dd HH:mm"));
    route->setData(Qt::UserRole, int(type));
    m_rows->setItem(row, 0, route);
    m_rows->setItem(row, 1, new QTableWidgetItem(ticket::type(type) + QString("  ·  余 %1\n").arg(leg.availableSeatCount)
                                                + ticket::money(leg.totalFare) + " / 人"));
    auto *position = new QComboBox;
    position->addItems({"不限","靠窗","靠过道","中间座"});
    auto *car = new QSpinBox;
    car->setRange(0, 9999);
    car->setSpecialValueText("不限");
    auto *relax = new QCheckBox("允许");
    m_rows->setCellWidget(row, 2, position);
    m_rows->setCellWidget(row, 3, car);
    m_rows->setCellWidget(row, 4, relax);
    connect(position, &QComboBox::currentIndexChanged, this, &WaitRequestDialog::invalidate);
    connect(car, &QSpinBox::valueChanged, this, &WaitRequestDialog::invalidate);
    connect(relax, &QCheckBox::toggled, this, &WaitRequestDialog::invalidate);
    if (!m_route) m_date->setDate(leg.arrivalTime.date());
    m_rows->scrollToBottom();
    invalidate();
    options();
}

void WaitRequestDialog::options()
{
    if (m_route) return;
    m_choices.clear();
    m_next->clear();
    m_next->setPlaceholderText("暂无可衔接车次");
    const auto &last = m_legs.last();
    QVector<TrainSearchResult> runs;
    TrainSearchQuery query{last.toStation, m_to->currentText(), m_date->date(), SeatClass(m_class->currentIndex()),
                           m_count, TrainSearchMode::Timetable};
    if (!m_app.search(query, TrainSortMode::DepartureTime, runs).ok()) return;
    for (const auto &r : runs) {
        if (last.arrivalTime.msecsTo(r.departureTime)<60000LL*m_app.settings().minTransferMinutes) continue;
        bool used=false;
        for (const auto &previous:m_legs) if (previous.runID==r.runID) used=true;
        if (used) continue;
        m_choices.append(r);
        m_next->addItem(r.trainNumber + "  " + r.departureTime.toString("HH:mm") + QString("  余 %1").arg(r.availableSeatCount));
    }
    if (!m_choices.isEmpty()) m_next->setCurrentIndex(0);
}

BookingRequest WaitRequestDialog::input() const
{
    BookingRequest r;
    r.selection=m_route;
    r.passengerCount = m_count;
    r.idempotencyKey = m_key;
    r.phoneNumber = m_phone->text().trimmed();
    for (const auto &name : m_names->text().split(QRegularExpression("[、,，]")))
        r.passengerNames.append(name.trimmed());
    for (int i = 0; i < m_rows->rowCount(); ++i) {
        const auto &leg = m_legs.at(i);
        SeatPreference p;
        p.seatClass = SeatClass(m_rows->item(i, 0)->data(Qt::UserRole).toInt());
        const int position = qobject_cast<QComboBox *>(m_rows->cellWidget(i, 2))->currentIndex();
        const int carriage = qobject_cast<QSpinBox *>(m_rows->cellWidget(i, 3))->value();
        if (position) p.seatPosition = SeatPosition(position - 1);
        if (carriage) p.preferredCarriage = carriage;
        p.allowFallback = qobject_cast<QCheckBox *>(m_rows->cellWidget(i, 4))->isChecked();
        r.legs.append({leg.runID, leg.fromIndex, leg.toIndex, leg.departureTime.date(), p});
    }
    return r;
}

void WaitRequestDialog::invalidate()
{
    m_preview = {};
    m_message->setText("候补期间不锁座，有票行程段也不预留。只有勾选「允许」才可放宽本段的位置和车厢偏好，席别保持不变。");
    m_send->setText("核对候补");
}

void WaitRequestDialog::submit()
{
    const auto r = input();
    if (m_preview.createTime.isValid()) {
        WaitOrder saved;
        auto status = m_app.waitlist().createWaitOrder(r, saved, &m_preview);
        if (!status.ok()) { invalidate(); m_message->setText(status.message); return; }
        m_preview = saved;
        accept();
        return;
    }
    auto status = m_app.waitlist().previewWaitOrder(r, m_preview);
    if (!status.ok()) { m_message->setText(status.message); return; }
    Money total = 0;
    for (const auto &leg : m_preview.requestedLegs) total += leg.fare * m_count; // 服务已验证乘加范围。
    m_message->setText(QString("%1 人  ·  %2 段  ·  整单 %3  ·  预计截止 %4（以实际提交时间为准）\n确认后同意按本次报价自动模拟出票。")
        .arg(m_count).arg(m_preview.expectedLegCount).arg(ticket::money(total)).arg(m_preview.deadline.toString("MM-dd HH:mm:ss")));
    m_send->setText("确认加入候补");
}
} // namespace rail::ui
