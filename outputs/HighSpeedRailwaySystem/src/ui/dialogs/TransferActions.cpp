// 比较与交易入口。进入嵌套窗口前复制所选路线，异步搜索刷新后不再借用旧列表的指针。
#include "ui/dialogs/TransferSearchDialog.h"
#include "ui/dialogs/WaitRequestDialog.h"
#include "ui/dialogs/WaitlistDialog.h"
#include "ui/dialogs/OrdersDialog.h"
#include "ui/dialogs/BookingDialog.h"
#include "infrastructure/ApplicationController.h"
#include "ui/Theme.h"
#include "TicketText.h"
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

namespace rail::ui {
TransferSearchDialog::TransferSearchDialog(ApplicationController &controller, QWidget *parent,
                                            std::optional<TrainSearchQuery> initial)
    : TransferSearchDialog(static_cast<const ApplicationController &>(controller),parent,initial)
{
    m_writer=&controller;
    for (auto *button:findChildren<QPushButton *>())
        if (button->property("writer").toBool()) button->show();
}

void TransferSearchDialog::actions(QVBoxLayout *root)
{
    auto *bar=new QHBoxLayout;
    auto button=[bar](QString name,QString text,bool write=true) {
        auto *item=new QPushButton(text);
        item->setObjectName(name);
        item->setAutoDefault(false);
        item->setProperty("writer",write);
        if (write) item->hide();
        bar->addWidget(item);
        return item;
    };
    auto *orders=button("journeyOrders","订单记录");
    auto *history=button("journeyQueue","候补中心");
    bar->addStretch();
    auto *hint=theme::label("查询不锁座，确认时复核整单","caption");
    hint->setObjectName("transferHelp");
    bar->addWidget(hint);
    m_detailButton=button("openTimeline","行程详情",false);
    m_detailButton->hide();
    m_compare=button("compareRoutes","方案对比",false);
    m_queue=button("waitJourney","整单候补");
    m_queue->setToolTip("任一段余票不足或无法满足指定偏好时，可整单候补");
    m_book=button("bookJourney","联程购票");
    m_book->setProperty("role","primary");
    root->addLayout(bar);
    connect(m_compare,&QPushButton::clicked,this,&TransferSearchDialog::compare);
    connect(orders,&QPushButton::clicked,this,[this] {
        if (m_writer && !m_passenger) OrdersDialog(*m_writer,this).exec();
        search();
    });
    connect(history,&QPushButton::clicked,this,[this] {
        if (m_writer && !m_passenger) WaitlistDialog(*m_writer,this).exec();
        search();
    });
    connect(m_book,&QPushButton::clicked,this,[this] {
        if (!m_writer || m_selected<0) return;
        const auto route=m_data.routes.at(m_selected);
        BookingDialog(*m_writer,route,this).exec();
        search();
    });
    connect(m_queue,&QPushButton::clicked,this,[this] {
        if (!m_writer || m_selected<0) return;
        const auto route=m_data.routes.at(m_selected);
        WaitRequestDialog dialog(*m_writer,route,this);
        if (dialog.exec()==QDialog::Accepted) {
            if (m_passenger)
                QMessageBox::information(this, "候补已提交", dialog.waitID() + "\n可在「我的订单」查看候补进度。");
            else WaitlistDialog(*m_writer,this,dialog.waitID()).exec();
        }
        search();
    });
}

void TransferSearchDialog::compare()
{
    const auto routes=m_data.routes;
    QDialog window(this);
    window.setObjectName("journeyComparison");
    window.setWindowTitle("当前方案对比");
    window.resize(925,410);
    auto *layout=new QVBoxLayout(&window);
    layout->setContentsMargins(24,24,24,22);
    layout->addWidget(theme::label("当前结果    /    方案对比","heading"));
    auto *table=new QTableWidget(int(routes.size()),7);
    table->setHorizontalHeaderLabels({"行程","换乘","全程","行驶","等候","全员合计","全程余票参考"});
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setAlternatingRowColors(true);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    table->horizontalHeader()->setStretchLastSection(true);
    table->verticalHeader()->setDefaultSectionSize(60);
    for (int i=0;i<routes.size();++i) {
        const auto &r=routes.at(i);
        const auto &t=r.itinerary;
        const auto total=t.legs.first().departureTime.msecsTo(t.legs.last().arrivalTime);
        qint64 ride=0;
        int seats=t.availableSeatsByLeg.first();
        for (int j=0;j<t.legs.size();++j) {
            const auto &e=t.legs.at(j);
            ride+=e.departureTime.msecsTo(e.arrivalTime);
            seats=qMin(seats,t.availableSeatsByLeg.at(j));
        }
        const QStringList cells{r.trainNumbers.join(" · ")+"\n"+t.legs.first().departureTime.toString("MM-dd HH:mm")+
             " → "+t.legs.last().arrivalTime.toString("MM-dd HH:mm"),QString::number(t.transferCount),
             ticket::elapsed(total),ticket::elapsed(ride),ticket::elapsed(total-ride),ticket::money(r.groupFare),
             QString("%1 人  ·  ").arg(seats)+(seats>=r.passengerCount?"可购":"需候补")};
        for (int col=0;col<cells.size();++col) {
            auto *item=new QTableWidgetItem(cells.at(col));
            item->setTextAlignment(Qt::AlignCenter);
            table->setItem(i,col,item);
        }
    }
    table->selectRow(m_selected);
    layout->addWidget(table);
    auto *use=new QPushButton("查看所选方案");
    use->setProperty("role","primary");
    layout->addWidget(use,0,Qt::AlignRight);
    connect(use,&QPushButton::clicked,&window,&QDialog::accept);
    // 展示期间若候补扫描导致查询刷新，不能用旧行号选择新路线。
    if (window.exec()==QDialog::Accepted && routes.constData()==m_data.routes.constData() && table->currentRow()>=0) {
        if (auto *card=findChild<QPushButton *>(QString("routeCard%1").arg(table->currentRow()))) card->click();
    }
}
} // namespace rail::ui
