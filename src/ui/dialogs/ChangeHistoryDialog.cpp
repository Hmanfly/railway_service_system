// 历史页仅从改签时冻结的快照绘制，包括乘客与座位的同序映射。
#include "ui/dialogs/ChangeHistoryDialog.h"
#include "ui/Theme.h"
#include "TicketText.h"
#include <QScrollArea>
#include <QComboBox>
#include <QLabel>
#include <QVBoxLayout>
#include <QPushButton>

namespace rail::ui {
namespace {
QLabel *line(const QString &text,const char *role="secondary")
{
    auto *label=theme::label(text,role);
    label->setWordWrap(true);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return label;
}

QWidget *column(const ChangeRecord &record,bool before,const QStringList &names,const QVector<int> &remaining)
{
    auto *pane=new QWidget;
    pane->setObjectName(before?"oldJourney":"newJourney");
    auto *stack=new QVBoxLayout(pane);
    stack->setContentsMargins(0,0,0,0);
    const auto &legs=before?record.previousLegs:record.newLegs;
    const auto &other=before?record.newLegs:record.previousLegs;
    const auto &schedule=before?record.previousSchedule:record.newSchedule;
    const auto period=schedule.first().departureTime.msecsTo(schedule.last().arrivalTime);
    stack->addWidget(line(QString("%1    /    %2 次换乘    ·    %3").arg(before?"原行程":"新行程")
        .arg(legs.size()-1).arg(ticket::elapsed(period)),before?"heading":"ticketPrice"));
    for (int i=0;i<legs.size();++i) {
        const auto &leg=legs.at(i);
        const auto &t=schedule.at(i);
        QString action=before?"移除":"新增";
        for (const auto &pair:other) {
            if (pair.runID==leg.runID && pair.fromIndex==leg.fromIndex && pair.toIndex==leg.toIndex)
                action=pair.seatIDs==leg.seatIDs && pair.seatClass==leg.seatClass?"保留":"换座";
        }
        auto *card=new QFrame;
        card->setProperty("role","card");
        auto *lines=new QVBoxLayout(card);
        lines->setContentsMargins(16,14,16,14);
        lines->setSpacing(6);
        QString info=QString("%1    %2    ·    %3    /    %4").arg(i+1,2,10,QChar('0'))
            .arg(t.trainNumber,ticket::type(leg.seatClass),action);
        if (!before && i<remaining.size()) info+=QString("    可选 %1 席").arg(remaining.at(i));
        lines->addWidget(line(info,before?"secondary":"current"));
        lines->addWidget(line("●   "+t.departureTime.toString("MM-dd  HH:mm")+"    "+t.fromStation,"metric"));
        lines->addWidget(line("│    单人  "+ticket::money(leg.farePerTicket),"caption"));
        lines->addWidget(line("●   "+t.arrivalTime.toString("MM-dd  HH:mm")+"    "+t.toStation,"metric"));
        QStringList assigned;
        for (int j=0;j<names.size();++j) assigned<<names.at(j)+"  ·  "+leg.seatIDs.at(j);
        lines->addWidget(line(assigned.join("     /     ")));
        stack->addWidget(card);
    }
    stack->addStretch();
    return pane;
}
}

QWidget *changeComparison(const ChangeRecord &c,const QStringList &names,const QVector<int> &remaining)
{
    auto *body=new QWidget;
    auto *layout=new QVBoxLayout(body);
    layout->setContentsMargins(0,6,12,8);
    layout->setSpacing(12);
    layout->addWidget(line("订单  "+c.orderID+"     /     改签  "+c.changeID,"caption"));
    auto *price=new QFrame;
    price->setObjectName("ticketCard");
    auto *prices=new QHBoxLayout(price);
    prices->setContentsMargins(20,16,20,16);
    prices->addWidget(line("原票款    "+ticket::money(c.previousAmount),"metric"),1);
    prices->addWidget(line("→    新票款    "+ticket::money(c.newAmount),"metric"),1);
    const auto amount=c.priceDifference;
    const auto text=amount>0?"模拟补款    "+ticket::money(amount):amount<0?"模拟退款    "+ticket::money(-amount)
        :QString("等价改签    无需结算");
    auto *delta=line(text,"ticketPrice");
    delta->setObjectName("changeDifference");
    prices->addWidget(delta,1);
    layout->addWidget(price);
    if (c.settlementStatus==SettlementStatus::Settled)
        layout->addWidget(line(QString("整单改签成功    ·    %1    ·    %2    /    课程设计模拟凭证")
            .arg(amount?"模拟结算完成":"无差额",c.changeTime.toString("yyyy-MM-dd HH:mm:ss")),"receipt"));
    auto *columns=new QHBoxLayout;
    columns->setSpacing(tokens::gap);
    columns->addWidget(column(c,true,names,remaining),1);
    columns->addWidget(column(c,false,names,remaining),1);
    layout->addLayout(columns);
    layout->addStretch();
    return body;
}

ChangeHistoryDialog::ChangeHistoryDialog(const Order &order,QWidget *parent):QDialog(parent)
{
    setObjectName("changeHistoryDialog");
    setWindowTitle("改签历史");
    resize(1080,690);
    auto *layout=new QVBoxLayout(this);
    layout->setContentsMargins(24,20,24,20);
    auto *bar=new QHBoxLayout;
    bar->addWidget(theme::label("改签历史","heading"));
    auto *records=new QComboBox;
    records->setObjectName("changeRecords");
    bar->addWidget(records,1);
    layout->addLayout(bar);
    auto *scroll=new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    layout->addWidget(scroll,1);
    for (const auto &c:order.changeHistory)
        records->addItem(QString("第 %1 次    ·    %2    /    %3").arg(records->count()+1)
            .arg(c.changeTime.toString("yyyy-MM-dd HH:mm:ss"),ticket::money(c.newAmount)));
    auto show=[order,scroll](int index) {
        if (index>=0) scroll->setWidget(changeComparison(order.changeHistory.at(index),order.passengerNames));
    };
    records->setCurrentIndex(records->count()-1);
    show(records->currentIndex());
    connect(records,&QComboBox::currentIndexChanged,this,show);
    auto *close=new QPushButton("关闭");
    layout->addWidget(close,0,Qt::AlignRight);
    connect(close,&QPushButton::clicked,this,&QDialog::accept);
}
}
