// 联程复用五步购票壳和同一套报价、成交服务。前四步只持有值副本。
#include "ui/dialogs/BookingDialog.h"
#include "ui/widgets/JourneySeatPicker.h"
#include "ui/widgets/RouteTimeline.h"
#include "ui/Theme.h"
#include "infrastructure/ApplicationController.h"
#include "services/JourneyRequest.h"
#include "services/OrderRules.h"
#include "TicketText.h"
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QStackedWidget>
#include <QScrollArea>
#include <QUuid>
#include <QVBoxLayout>

namespace rail::ui {
BookingDialog::BookingDialog(ApplicationController &app, const TransferRoute &trip, QWidget *parent)
    : QDialog(parent), m_service(app.bookings()), m_demo(app.isDemo())
{
    m_request=journey::fromRoute(trip,QUuid::createUuid().toString(QUuid::WithoutBraces));
    setup(app,nullptr,nullptr);
    resize(1000,720);
}

void BookingDialog::journeyPages(ApplicationController &app)
{
    auto *details=new QScrollArea;
    details->setWidgetResizable(true);
    details->setWidget(new RouteTimeline(*m_request.selection,app.settings().animationEnabled));
    m_pages->addWidget(details);
    auto *contacts=passengers(m_request.passengerCount);
    if (m_demo && m_request.passengerCount==2) {
        auto *sample=new QPushButton("填入模拟乘客");
        sample->setObjectName("journeySample");
        sample->setAutoDefault(false);
        contacts->layout()->addWidget(sample);
        connect(sample,&QPushButton::clicked,this,[this,pair=app.demoPassengers(0)] {
            m_phone->setText(pair.second);
            for (int i=0;i<m_names.size();++i) m_names[i]->setText(pair.first.value(i));
        });
    }
    m_pages->addWidget(contacts);
    m_picker=new JourneySeatPicker(app,m_request);
    m_pages->addWidget(m_picker);
    m_journeySummary=new QScrollArea;
    m_journeySummary->setWidgetResizable(true);
    m_journeySummary->setFrameShape(QFrame::NoFrame);
    m_pages->addWidget(m_journeySummary);
}

void BookingDialog::showJourneyStep(int step)
{
    const QStringList titles{"确认完整路线","填写乘客信息","逐段选座 · 候选方案","整单确认 · 尚未锁座","联程电子车票"};
    m_title->setText(step == 4 && m_request.legs.size() == 1 ? "电子车票" : titles.at(step));
    m_pages->setCurrentIndex(qMin(step,3));
    if (step==1) {
        m_next->setText("逐段选座");
        m_phone->setFocus();
    }
    if (step==2) m_picker->refresh();
    if (step>=3) ticketPage(step==4);
    const auto total=step==4 ? m_ticket.totalAmount : step==3 ? m_offer.totalAmount : m_request.selection->groupFare;
    m_amount->setText(QString("%1 段    ·    %2 人    ·    合计  %3").arg(m_request.legs.size())
                      .arg(m_request.passengerCount).arg(ticket::money(total)));
}

bool BookingDialog::prepareJourney()
{
    if (m_step!=1 && m_step!=2) return true;
    ServiceResult result;
    if (m_step==1) {
        m_request.phoneNumber=m_phone->text().trimmed();
        m_request.passengerNames.clear();
        for (auto *name:m_names) m_request.passengerNames.append(name->text().trimmed());
        result=orders::passengers(m_request.phoneNumber,m_request.passengerNames,
                                  m_request.passengerCount,m_request.idempotencyKey);
    } else {
        result=m_picker->apply(m_request);
        if (result.ok()) result=m_service.previewBooking(m_request,m_offer);
    }
    if (!result.ok()) {
        m_error->setText(result.message);
        m_error->show();
    }
    return result.ok();
}

// 正式页按订单中的乘客下标取各段座位。查询时的余票和候选分配均不作出票依据。
void BookingDialog::ticketPage(bool issued)
{
    auto *page=new QWidget;
    auto *list=new QVBoxLayout(page);
    list->setSpacing(7);
    list->setSizeConstraint(QLayout::SetMinimumSize);
    const auto &legs=issued ? m_ticket.legs : m_offer.legs;
    const auto &names=issued ? m_ticket.passengerNames : m_request.passengerNames;
    const QString title=issued ? "已出票    /    "+m_ticket.orderID : "待最终确认    /    "+m_request.phoneNumber;
    auto *receipt=theme::label(title,"receipt");
    receipt->setObjectName("orderReceipt");
    receipt->setWordWrap(true);
    receipt->setTextInteractionFlags(Qt::TextSelectableByMouse);
    list->addWidget(receipt);
    const auto &route=m_request.selection->itinerary;
    auto *headline=theme::label(route.legs.first().fromStation+"  →  "+route.legs.last().toStation+
        "     ·     "+QString::number(route.transferCount)+" 次换乘     ·     "+
        (issued ? "本地课程设计模拟凭证    "+m_ticket.createTime.toString("yyyy-MM-dd HH:mm:ss") :
                  "请核对每位乘客的全部座位，确认后一次性提交"),"secondary");
    headline->setWordWrap(true);
    list->addWidget(headline);
    QDateTime last;
    for (int i=0;i<legs.size();++i) {
        const auto &leg=legs.at(i);
        const auto info=m_service.describe(leg);
        const auto depart=info.from.departureTime;
        if (i) list->addWidget(theme::label(QString("    %1   换乘等待  %2 分钟").arg(info.from.stationName)
                                             .arg(last.secsTo(depart)/60.0,0,'g',6),"caption"));
        last=info.to.arrivalTime;
        auto *header=new QPushButton(QString("%1     %2     %3  →  %4       %5 – %6       %7    %8 / 人")
            .arg(i+1,2,10,QChar('0')).arg(info.number,info.from.stationName,info.to.stationName,
                depart.toString("MM-dd HH:mm"),last.toString("MM-dd HH:mm"),
                ticket::type(leg.seatClass),ticket::money(leg.farePerTicket)));
        header->setProperty("role","ticketLeg");
        const auto titleText=header->text();
        header->setText("▾     "+titleText);
        connect(header,&QPushButton::toggled,header,[header,titleText](bool expanded) {
            header->setText((expanded ? "▾     " : "▸     ")+titleText);
        });
        header->setCheckable(true);
        header->setAutoDefault(false);
        header->setChecked(true);
        header->setToolTip("展开或收起本段座位");
        header->setObjectName(QString("ticketLeg%1").arg(i));
        list->addWidget(header);
        QStringList seats;
        for (int j=0;j<names.size();++j)
            seats.append(QString("%1    %2 车  %3").arg(names[j]).arg(info.seats.at(j).carriage).arg(leg.seatIDs[j]));
        auto *row=theme::label((issued?"已出票     ":"待确认     ")+seats.join("       /       "),"current");
        row->setTextFormat(Qt::PlainText);
        row->setWordWrap(true);
        row->setObjectName(QString("ticketSeats%1").arg(i));
        list->addWidget(row);
        connect(header,&QPushButton::toggled,row,&QWidget::setVisible);
    }
    list->addStretch();
    m_journeySummary->setWidget(page);
}
} // namespace rail::ui
