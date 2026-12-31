// 仅在主线程取值与显示，后台任务不持有控制器或窗口指针。
#include "services/StatisticsService.h"
#include "ui/pages/StatisticsPage.h"
#include "StatisticsPanels.h"
#include "infrastructure/ApplicationController.h"
#include "infrastructure/StatisticsCsv.h"
#include "ui/Theme.h"
#include <QtConcurrent>
#include <QComboBox>
#include <QDateEdit>
#include <QFileDialog>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QTabWidget>
#include <QVBoxLayout>

namespace rail::ui {
namespace {
QComboBox *combo(QHBoxLayout *line,QString name,QStringList labels)
{
    auto *c=new QComboBox;
    c->setObjectName(name);
    c->addItems(labels);
    c->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    c->setMinimumWidth(122);
    line->addWidget(c,1);
    return c;
}
}
StatisticsPage::StatisticsPage(ApplicationController &app,QWidget *parent):QDialog(parent),m_app(app)
{
    setWindowTitle("Aurora Rail  ·  经营与调度分析");
    setObjectName("statisticsPage");
    setMinimumSize(900,540);
    resize(1360,860);
    auto *root=new QVBoxLayout(this);
    root->setContentsMargins(0,0,0,0);
    auto *scroll=new QScrollArea;
    scroll->setWidgetResizable(true); scroll->setFrameShape(QFrame::NoFrame);
    auto *content=new QWidget;
    m_layout=new QVBoxLayout(content);
    m_layout->setContentsMargins(22,18,22,18);
    m_layout->setSpacing(12);
    controls(m_layout);
    m_layout->setAlignment(Qt::AlignTop);
    scroll->setWidget(content);
    root->addWidget(scroll);
    // 短间隔检查仅比较两个标量，跨日或本地事务发布后才重新遍历。
    auto *timer=new QTimer(this);
    connect(timer,&QTimer::timeout,this,[this] {
        if (m_revision!=m_app.revision() || m_day!=stats::day(m_app.now())) refresh();
    });
    connect(&app,&ApplicationController::plansChanged,this,[this]{
        populateRuns();
        refresh();
    });
    timer->start(450);
    refresh();
}

void StatisticsPage::controls(QVBoxLayout *layout)
{
    auto *head=new QHBoxLayout;
    head->addWidget(theme::label("经营与调度分析","heading"));
    head->addWidget(theme::label(m_app.isDemo()?"课程模拟数据":"本地业务数据","current"));
    head->addStretch();
    auto *reload=new QPushButton("刷新");
    reload->setObjectName("refreshStats");
    head->addWidget(reload);
    m_kind=combo(head,"report",StatisticsCsv::names());
    m_kind->setMaximumWidth(155);
    m_export=new QPushButton("导出 CSV");
    m_export->setObjectName("exportStats");
    m_export->setProperty("role","primary");
    head->addWidget(m_export);
    auto *close=new QPushButton("返回");
    head->addWidget(close);
    layout->addLayout(head);
    connect(close,&QPushButton::clicked,this,&QDialog::accept);
    connect(reload,&QPushButton::clicked,this,&StatisticsPage::refresh);
    connect(m_export,&QPushButton::clicked,this,&StatisticsPage::exportReport);

    auto *date=new QHBoxLayout;
    layout->addLayout(date);
    m_range=combo(date,"range",{"全部时间","今日","最近 7 天","最近 30 天","本月","自定义"});
    auto edit=[&](QString name) {
        auto *e=new QDateEdit(stats::day(m_app.now()));
        e->setObjectName(name); e->setDisplayFormat("yyyy-MM-dd");
        e->setCalendarPopup(true); e->hide(); date->addWidget(e);
        connect(e,&QDateEdit::dateChanged,this,&StatisticsPage::refresh);
        return e;
    };
    m_from=edit("startDate"); m_to=edit("endDate");
    m_to->setToolTip("包含结束当天");
    m_basis=combo(date,"basis",{"交易日期","乘车日期"});
    m_group=combo(date,"group",{"按日","按周","按月"});
    m_wait=combo(date,"waitDate",{"候补创建日","候补完成日"});
    auto *filter=new QHBoxLayout;
    layout->addLayout(filter);
    m_run=combo(filter,"run",{"全部运行实例"});
    m_run->setMinimumWidth(182);
    filter->setStretch(0,2);
    populateRuns();
    m_class=combo(filter,"seatClass",{"全部席别","二等座","一等座","商务座"});
    m_status=combo(filter,"orderState",{"全部订单","有效订单","已退票","已取消"});
    m_journey=combo(filter,"journey",{"全部行程","直达","换乘"});
    m_source=combo(filter,"source",{"全部来源","直接购票","候补兑现","来源未知"});
    for (auto *c:{m_range,m_basis,m_group,m_wait,m_run,m_class,m_status,m_journey,m_source})
        connect(c,&QComboBox::currentIndexChanged,this,&StatisticsPage::refresh);
    m_note=theme::label({},"caption");
    m_note->setObjectName("computedAt"); m_note->setWordWrap(true); m_note->setTextFormat(Qt::PlainText);
    layout->addWidget(m_note);
}

StatisticsQuery StatisticsPage::query() const
{
    StatisticsQuery q;
    const int preset=m_range->currentIndex();
    if (preset) {
        const QDate starts[]={{},m_day,m_day.addDays(-6),m_day.addDays(-29),m_day.addDays(1-m_day.day()),m_from->date()};
        q.start=starts[preset];
        q.end=(preset==5?m_to->date():m_day).addDays(1);
    }
    q.basis=DateBasis(m_basis->currentIndex());
    q.completedWaits=m_wait->currentIndex()==1;
    q.group=GroupBy(m_group->currentIndex());
    q.runID=m_run->currentData().toString();
    if (m_class->currentIndex()) q.seatClass=SeatClass(m_class->currentIndex()-1);
    if (m_status->currentIndex()) q.status=OrderStatus(m_status->currentIndex()-1);
    q.journey=JourneyKind(m_journey->currentIndex());
    q.source=OrderSource(m_source->currentIndex());
    return q;
}

void StatisticsPage::populateRuns()
{
    const auto selected=m_run->currentData();
    QSignalBlocker block(m_run);
    m_run->clear();m_run->addItem("全部运行实例");
    for (const auto &t:m_app.admin().list()) {
        auto title=t.trainNumber+"  "+t.serviceDate.toString(Qt::ISODate)+"  "+t.runID;
        m_run->addItem(title,t.runID);
        m_run->setItemData(m_run->count()-1,title,Qt::ToolTipRole);
    }
    m_run->setCurrentIndex(qMax(0,m_run->findData(selected)));
}

void StatisticsPage::refresh()
{
    const auto generation=++m_generation;
    m_revision=m_app.revision();
    m_day=stats::day(m_app.now());
    m_from->setVisible(m_range->currentIndex()==5);
    m_to->setVisible(m_range->currentIndex()==5);
    m_run->setToolTip(m_run->currentText());
    m_run->setMinimumWidth(qMax(182,m_run->fontMetrics().horizontalAdvance(m_run->currentText())+40));
    m_export->setEnabled(false);
    if (m_body) {
        m_tab=m_body->findChild<QTabWidget *>("analysisTabs")->currentIndex();
        delete m_body;
        m_body=nullptr;
    }
    StatisticsSnapshot s;
    if (auto status=m_app.statisticsSnapshot(s); !status.ok()) {
        m_note->setText("数据未就绪  ·  "+status.message);
        return;
    }
    m_note->setText("正在核对订单与库存…");
    using Output=QPair<ServiceResult,StatisticsResult>;
    auto *job=new QFutureWatcher<Output>(this);
    connect(job,&QFutureWatcher<Output>::finished,this,[this,generation,job]{
        job->deleteLater();
        if (generation!=m_generation) return;
        if (m_revision!=m_app.revision()) {refresh(); return;}
        auto result=job->result();
        if (result.first.ok()) publish(std::move(result.second));
        else m_note->setText("无法统计  ·  "+result.first.message);
    });
    job->setFuture(QtConcurrent::run([s=std::move(s),q=query()]{
        StatisticsResult r;
        auto status=StatisticsService::calculate(s,q,r);
        return Output{status,std::move(r)};
    }));
}

void StatisticsPage::publish(StatisticsResult result)
{
    m_result=std::move(result);
    auto &r=m_result;
    auto range=r.query.allTime()?QString("全期"):r.query.start.toString(Qt::ISODate)+" 至 "+r.query.end.addDays(-1).toString(Qt::ISODate);
    QString status=QString("北京时间  %1    /    修订 %2    /    %3").arg(r.generatedAt.toString("yyyy-MM-dd HH:mm:ss")).arg(r.revision).arg(range);
    if (r.finance.trends.isEmpty() && !r.passengers.orders && !r.waits.total) status+="    ·    暂无符合条件的交易或申请";
    if (!r.warnings.isEmpty()) status+="    ·    "+r.warnings.join("  /  ");
    m_note->setText(status);
    m_body=analysisPanels(r,m_app.settings().animationEnabled,m_tab);
    m_layout->addWidget(m_body,1);
    m_export->setEnabled(true);
}

void StatisticsPage::exportReport()
{
    // 文件选择器可运行嵌套事件循环，固定点击时的快照和报表种类。
    const auto copy=m_result;
    const auto kind=Report(m_kind->currentIndex());
    const auto path=QFileDialog::getSaveFileName(this,"导出统计",m_kind->currentText()+".csv","CSV (*.csv)");
    if (path.isEmpty()) return;
    auto status=StatisticsCsv::save(copy,kind,path);
    if (!status.ok()) QMessageBox::warning(this,"导出失败",status.message);
    else QMessageBox::information(this,"导出完成",path);
}
}
