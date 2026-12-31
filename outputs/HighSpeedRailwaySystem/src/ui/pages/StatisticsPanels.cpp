// 面板只做结果投影。钻取使用图表所在修订的记录编号或库存视图。
#include "StatisticsPanels.h"
#include "ui/Theme.h"
#include "ui/StatisticsText.h"
#include "ui/widgets/StatisticsChart.h"
#include "ui/widgets/InventoryMatrix.h"
#include <QComboBox>
#include <QDialog>
#include <QLabel>
#include <QListWidget>
#include <QScrollArea>
#include <QTabWidget>
#include <QVBoxLayout>

namespace rail::ui {
namespace {
using namespace statText;
using namespace stats;
using Chart=StatisticsChart;
QLabel *note(QString title,const char *role="secondary")
{
    auto *label=theme::label(title,role);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    return label;
}

QVBoxLayout *panel(QBoxLayout *row,QString title)
{
    auto *frame=new QFrame;
    frame->setProperty("role","card");
    row->addWidget(frame,1);
    auto *column=new QVBoxLayout(frame);
    column->setContentsMargins(16,13,16,13); column->setSpacing(9);
    if (!title.isEmpty()) column->addWidget(theme::label(title,"metric"));
    return column;
}

void metrics(QVBoxLayout *layout,const StatisticsResult &r)
{
    auto *row=new QHBoxLayout;
    layout->addLayout(row);
    auto tile=[&](QString label,QString value,QString caption) {
        auto *box=panel(row,{});
        box->addWidget(theme::label(label,"secondary"));
        box->addWidget(theme::label(value,"ticketPrice"));
        box->addWidget(theme::label(caption,"caption"));
    };
    tile("累计净收入",money(r.finance.net),"模拟资金变动");
    tile("原始销售额",money(r.finance.sales),"首次成交");
    tile("有效订单",QString::number(r.passengers.active),"所选范围内");
    tile("乘客人次",QString::number(r.passengers.people),"每单人数之和");
    tile("区间客座率",rate(r.inventory.occupied,r.inventory.cells),"当前加权");
    tile("候补兑现率",percent(r.waits.closedSuccess),"已结束申请");
}

void records(QWidget *parent,QString caption,QStringList ids)
{
    QDialog dialog(parent);
    dialog.setWindowTitle(caption);
    dialog.resize(490,420);
    auto *layout=new QVBoxLayout(&dialog);
    layout->addWidget(note(QString("%1   ·   %2 条记录").arg(caption).arg(ids.size()),"heading"));
    auto *list=new QListWidget;
    list->setObjectName("recordIDs");
    list->addItems(ids);
    layout->addWidget(list);
    dialog.exec();
}

class AdaptiveRow : public QWidget {
public:
    QBoxLayout *row=new QHBoxLayout(this);
    explicit AdaptiveRow(int threshold):m_threshold(threshold) {row->setContentsMargins(0,10,0,0);}
protected:
    void resizeEvent(QResizeEvent *) override {
        row->setDirection(width()<m_threshold?QBoxLayout::TopToBottom:QBoxLayout::LeftToRight);
    }
private:
    int m_threshold;
};

QWidget *finance(const Finance &f,bool animate)
{
    auto *page=new AdaptiveRow(1150);
    page->row->setDirection(QBoxLayout::TopToBottom);
    auto *left=panel(page->row,"资金趋势    /    元");
    auto *right=panel(page->row,"收入构成    /    元");
    auto *trend=new Chart(Chart::Trend,animate);
    auto *waterfall=new Chart(Chart::Waterfall,animate);
    trend->showFinance(f); waterfall->showFinance(f);
    left->addWidget(trend,1); right->addWidget(waterfall,1);
    left->addWidget(note("按实际交易时间分组，仅展示有交易的时段。点击图例切换系列。","caption"));
    left->addWidget(note(QString("直接购票 %1     候补出票 %2     来源未知 %3").arg(money(f.direct),money(f.fulfilled),money(f.unknown))));
    right->addWidget(note(f.reconciliation,f.balanced?"status":"secondary"));
    right->addWidget(note(QString("售票 %1 张    已知退票 %2 张    平均成交 %3    当前有效票款 %4")
                          .arg(f.tickets).arg(f.refundedTickets).arg(money(f.meanSale),money(f.activeAmount))));
    return page;
}

void detail(QWidget *owner,const TrainUse &t,int index)
{
    const auto &part=t.intervals.at(index);
    QDialog dialog(owner);
    dialog.resize(920,550);
    dialog.setWindowTitle("区间库存明细");
    auto *box=new QVBoxLayout(&dialog);
    box->addWidget(note(QString("%1   %2 → %3    可用 %4 / %5").arg(t.runID,part.from,part.to).arg(part.available()).arg(part.capacity),"heading"));
    auto *tabs=new QTabWidget;
    for (auto v:t.views) {
        v.fromIndex=index; v.toIndex=index+1;
        for (auto &s:v.rows) s.available=!s.owners.at(index);
        auto *matrix=new InventoryMatrix;
        matrix->display(v);
        matrix->horizontalHeaderItem(2)->setText("选中区间");
        tabs->addTab(matrix,className(v.seatClass));
    }
    box->addWidget(tabs);
    dialog.exec();
}

QWidget *heat(const InventoryStats &inv,bool animate)
{
    auto *page=new QWidget;
    auto *col=new QVBoxLayout(page);
    auto *selector=new QComboBox;
    selector->setObjectName("heatRun");
    for (const auto &t:inv.runs) selector->addItem(t.number+"    "+t.date.toString(Qt::ISODate)+"    "+t.runID,t.runID);
    auto *line=new QHBoxLayout;
    col->addLayout(line);
    line->addWidget(selector);
    auto *title=note({},"current"); line->addWidget(title,1);
    auto *area=new QScrollArea;
    area->setFrameShape(QFrame::NoFrame);
    area->setMinimumHeight(345);
    auto *chart=new Chart(Chart::Heatmap,animate);
    area->setWidget(chart); area->setWidgetResizable(true);
    col->addWidget(area,1);
    col->addWidget(note("当前库存按实例及席别展示。乘车日期按列车始发日筛选。点击区间查看明细，琥珀色表示占用达到 75%。","caption"));
    auto select=[=](int i){
        const auto &t=inv.runs.at(i);
        chart->showTrain(t);
        title->setText(QString("物理座 %1    全程可用 %2    占用 %3 格    空闲 %4 格    客座率 %5")
            .arg(t.seats).arg(t.through).arg(t.occupied).arg(t.cells-t.occupied).arg(rate(t.occupied,t.cells)));
    };
    QObject::connect(selector,&QComboBox::currentIndexChanged,page,select);
    if (selector->count()) select(0);
    QObject::connect(chart,&Chart::selected,page,[=](int i){detail(page,inv.runs.at(selector->currentIndex()),i);});
    return page;
}

QWidget *ranking(const StatisticsResult &r,bool animate,QTabWidget *tabs)
{
    const auto &v=r.passengers;
    auto *page=new AdaptiveRow(860);
    auto *left=panel(page->row,"客运排行    /    前十");
    auto *pick=new QComboBox; pick->setObjectName("rankBy");
    pick->addItems({"乘车席位数","关联有效订单数","平均区间客座率","热门乘车区间","出发站人次","到达站人次","席别席位数","高占用站间区间"});
    left->addWidget(pick);
    QVector<Ranks> sets={v.trains,v.activeTrains,r.inventory.busiest,v.sections,v.starts,v.ends,v.classes,r.inventory.sections};
    auto *chart=new Chart(Chart::Ranking,animate);
    chart->setMinimumHeight(295); left->addWidget(chart,1);
    chart->showRanks(sets.first());
    QObject::connect(pick,&QComboBox::currentIndexChanged,page,[=](int i){chart->showRanks(sets.at(i));});
    QObject::connect(chart,&Chart::selected,page,[=](int i){
        auto *run=tabs->findChild<QComboBox *>("heatRun");
        int id=run->findData(sets.at(pick->currentIndex()).at(i).runID);
        if (id>=0) {run->setCurrentIndex(id); tabs->setCurrentIndex(1);}
    });
    auto *right=panel(page->row,"订单结构");
    right->addWidget(note(QString("全部 %1     有效 %2     退票 %3     取消 %4").arg(v.orders).arg(v.active).arg(v.refunded).arg(v.cancelled),"current"));
    right->addWidget(note(QString("直接购票 %1     候补出票 %2     来源未知 %3").arg(v.directSales).arg(v.fulfilled).arg(v.unknown)));
    right->addWidget(note(QString("直达 %1 单     联程 %2 单").arg(v.current.counts[0]).arg(v.orders-v.current.counts[0])));
    right->addWidget(note(QString("整单乘客 %1 人次     行程段席位 %2 个").arg(v.people).arg(v.legSeats)));
    right->addStretch();
    right->addWidget(note("同号不同日期按运行实例分别排名。点击有对应库存的车次查看热力图。客运按最新行程统计，交易日期取首次成交日。"));
    return page;
}

QWidget *waiting(const WaitStats &w,bool animate)
{
    auto *page=new AdaptiveRow(860);
    auto *left=panel(page->row,"申请去向    /    点击分类查看候补编号");
    auto *chart=new Chart(Chart::Waits,animate);
    chart->showWaits(w); left->addWidget(chart,1);
    QObject::connect(chart,&Chart::selected,page,[=](int i){records(page,states[i],w.records[i]);});
    left->addWidget(note(QString("单段兑现 %1 / %2    联程兑现 %3 / %4")
        .arg(w.fulfilled-w.multiFulfilled).arg(w.total-w.multi).arg(w.multiFulfilled).arg(w.multi)));
    left->addWidget(note(QString("全体成功占比（含等待） %1    已结束兑现率 %2")
                         .arg(percent(w.success),percent(w.closedSuccess)),"current"));
    auto *right=panel(page->row,"队列调度    /    整单满足后兑现");
    right->addWidget(note(QString("兑现等待    平均 %1 分钟    最长 %2 分钟").arg(decimal(w.meanMinutes),decimal(w.maxMinutes)),"current"));
    right->addWidget(note(QString("总尝试 %1 次    平均 %2 次    曾被跳过 %3 单").arg(w.attempts).arg(decimal(w.meanAttempts)).arg(w.bypassed)));
    right->addWidget(note(QString("累计跳过 %1 次    平均 %2 次    单笔最多 %3 次").arg(w.bypasses).arg(decimal(w.meanBypass)).arg(w.maxBypass)));
    QStringList groups;
    for (auto it=w.attemptCounts.cbegin();it!=w.attemptCounts.cend();++it) groups<<QString("%1 次 · %2 单").arg(it.key()).arg(it.value());
    right->addWidget(note("尝试次数分布    "+(groups.isEmpty()?"—":groups.join("     ")),"caption"));
    right->addWidget(note(QString("正在等待（分钟）    <15  %1 单    15–<30  %2 单    30–<60  %3 单    ≥60  %4 单")
        .arg(w.ages[0]).arg(w.ages[1]).arg(w.ages[2]).arg(w.ages[3]),"caption"));
    right->addStretch();
    right->addWidget(note("FIFO 优先，按入队顺序尝试，暂时无法整单满足时允许跳过。时间取候补创建或完成日期，订单状态和来源筛选不影响申请。"));
    return page;
}

QWidget *journeys(const PassengerStats &v,const Finance &f,bool animate)
{
    auto *page=new AdaptiveRow(860);
    auto *left=panel(page->row,"换乘分布    /    点击柱体查看订单编号");
    auto *which=new QComboBox;
    which->addItems({"最新行程","首次成交行程"}); left->addWidget(which);
    auto *chart=new Chart(Chart::Trips,animate); left->addWidget(chart,1);
    auto *desc=note({}); left->addWidget(desc);
    auto select=[=](int i){
        auto &j=i?v.original:v.current;
        chart->showTrips(j);
        desc->setText(QString("每单平均换乘 %1 次    平均旅行 %2 分钟\n每次换乘平均等待 %3 分钟    联程均价 %4")
                      .arg(decimal(j.meanTransfers),decimal(j.meanMinutes),decimal(j.meanWaitMinutes),money(j.meanFare)));
    };
    select(0);
    QObject::connect(which,&QComboBox::currentIndexChanged,page,select);
    QObject::connect(chart,&Chart::selected,page,[=](int i){
        records(page,statText::trips[i],(which->currentIndex()?v.original:v.current).orders[i]);
    });
    auto *right=panel(page->row,"改签经营分析");
    auto &c=f.changes;
    right->addWidget(note(QString("改签 %1 次    涉及 %2 单    多次改签 %3 单").arg(c.count()).arg(c.orders).arg(c.repeated),"current"));
    right->addWidget(note(QString("涨价 %1 次     降价 %2 次     同价 %3 次").arg(c.up).arg(c.down).arg(c.even)));
    right->addWidget(note(QString("补收 %1     退差 %2").arg(money(f.payments),money(f.differences))));
    right->addWidget(note("差额净值   "+money(f.payments-f.differences),"ticketPrice"));
    right->addWidget(note("每次平均差额   "+money(c.meanDifference)));
    right->addStretch();
    right->addWidget(note("换乘按整单计数，改签按操作计数。同一订单的多次改签分别计入发生时段。","caption"));
    return page;
}
}
QWidget *analysisPanels(const StatisticsResult &r,bool animate,int tab)
{
    auto *body=new QWidget;
    auto *box=new QVBoxLayout(body);
    box->setContentsMargins(0,0,0,0);
    box->setSpacing(14);
    metrics(box,r);
    auto *tabs=new QTabWidget;
    tabs->setObjectName("analysisTabs");
    tabs->addTab(finance(r.finance,animate),"收入分析");
    tabs->addTab(heat(r.inventory,animate),"库存热力");
    tabs->addTab(ranking(r,animate,tabs),"客运排行");
    tabs->addTab(waiting(r.waits,animate),"候补调度");
    tabs->addTab(journeys(r.passengers,r.finance,animate),"换乘与改签");
    tabs->setCurrentIndex(tab);
    box->addWidget(tabs,1);
    return body;
}
}
