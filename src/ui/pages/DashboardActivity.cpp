// 首页只按需计算资金和客流，不为一张趋势图构造整套座位矩阵。
#include "ui/pages/DashboardPage.h"
#include "ui/Theme.h"
#include "ui/widgets/StatisticsChart.h"
#include "ui/widgets/PlanStrip.h"
#include "services/FinancialStatistics.h"
#include "services/PassengerStatistics.h"
#include "infrastructure/ApplicationController.h"
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

namespace rail::ui {
void DashboardPage::activity(ApplicationController &app)
{
    auto *old=m_activity->takeWidget();
    if (old) old->deleteLater();
    auto *body=new QFrame;
    body->setProperty("role","card");
    auto *grid=new QGridLayout(body);
    m_activity->setWidget(body);
    StatisticsSnapshot snapshot;
    stats::Selection scope;
    stats::Finance finance;
    stats::PassengerStats passengers;
    auto status=app.statisticsSnapshot(snapshot);
    if (status.ok()) status=scope.index(snapshot);
    if (status.ok()) status=stats::financial(snapshot,scope,finance);
    if (status.ok()) status=stats::passengers(snapshot,scope,passengers);
    if (!status.ok()) {grid->addWidget(theme::label(status.message,"secondary"));return;}
    grid->addWidget(theme::label("模拟收支    /    日趋势","current"),0,0);
    auto *chart=new StatisticsChart(StatisticsChart::Trend,app.settings().animationEnabled);
    chart->showFinance(finance);
    grid->addWidget(chart,1,0);
    auto *rail=new QVBoxLayout;
    grid->addLayout(rail,1,1);
    grid->setColumnStretch(0,3);grid->setColumnStretch(1,2);
    grid->addWidget(theme::label("车次排行    /    全期售出人段，含已退","current"),0,1);
    for (const auto &r:passengers.trains.mid(0,3))
        rail->addWidget(theme::label(QString("%1    ·    %2").arg(r.label).arg(r.value),"secondary"));
    if (passengers.trains.isEmpty()) rail->addWidget(theme::label("暂无售出记录","caption"));
    QStringList share;
    for (const auto &c:passengers.classes) if (passengers.legSeats)
        share<<c.label+" "+QString::number(100.0*c.value/passengers.legSeats,'f',1)+"%";
    rail->addWidget(theme::label(share.isEmpty()?"暂无席别分布":share.join("   "),"caption"));
    rail->addSpacing(tokens::medium);
    rail->addWidget(theme::label("近期票务活动","current"));
    if (snapshot.logs.isEmpty()) rail->addWidget(theme::label("暂无票务日志","secondary"));
    for (int i=int(snapshot.logs.size())-1;i>=0 && i>=snapshot.logs.size()-3;--i) {
        const auto &log=snapshot.logs.at(i);
        rail->addWidget(theme::label(log.operationTime.toString("MM-dd HH:mm")+"    "+log.description,"secondary"));
    }
    rail->addStretch();
    if (snapshot.runs.isEmpty()) return;
    auto t=snapshot.runs.first();
    if (!passengers.trains.isEmpty()) {
        auto *run=scope.runs.value(passengers.trains.first().runID);
        if (run) t=*run;
    }
    auto *line=new PlanStrip(app.settings().animationEnabled);
    line->route(t);
    grid->addWidget(theme::label("运行线路    /    "+t.trainNumber+"    "+t.serviceDate.toString(Qt::ISODate),"current"),2,0,1,2);
    grid->addWidget(line,3,0,1,2);
}
}
