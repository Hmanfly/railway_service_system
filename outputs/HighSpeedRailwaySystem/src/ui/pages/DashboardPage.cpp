// 组织首页的品牌区和经营概览，不读取文件或推断业务数字。
#include "ui/pages/DashboardPage.h"

#include "ui/Theme.h"
#include "ui/StatisticsText.h"
#include "infrastructure/ApplicationController.h"
#include "ui/widgets/Banner.h"

#include <QGridLayout>
#include <QLabel>
#include <QScrollArea>
#include <QPushButton>
#include <QVBoxLayout>
#include <array>

namespace rail::ui {
namespace {

struct Metric {
    const char *title;
    const char *unit;
    const char *icon;
    const char *color;
};

constexpr std::array<Metric, 6> metrics{{
    {"运行车次", "列", "train", tokens::cyan},
    {"有效订单", "笔", "orders", tokens::blue},
    {"今日售票", "张", "ticket", tokens::success},
    {"等待候补", "笔", "wait", tokens::warning},
    {"今日退票", "张", "refund", tokens::error},
    {"今日模拟净收入", "元", "wallet", tokens::violet}
}};

QFrame *emptyCard(const Metric &metric)
{
    auto *card = new QFrame;
    card->setProperty("role", "card");
    card->setAccessibleName(QString("%1，数据未接入").arg(metric.title));
    auto *layout = new QGridLayout(card);
    layout->setContentsMargins(tokens::large, tokens::gap, tokens::large, tokens::gap);
    layout->setVerticalSpacing(tokens::small);
    layout->addWidget(theme::label(metric.title, "metric"), 0, 0, Qt::AlignVCenter);
    layout->addWidget(theme::badge(metric.icon, metric.color, 46), 0, 1, Qt::AlignRight);

    auto *valueRow = new QHBoxLayout;
    auto *value = theme::label("—", "value");
    value->setObjectName("metricValue");
    value->setAccessibleName("数据未接入");
    valueRow->setSpacing(tokens::medium);
    valueRow->addWidget(value);
    valueRow->addWidget(theme::label(metric.unit, "secondary"));
    valueRow->addStretch();
    layout->addLayout(valueRow, 1, 0, 1, 2);
    return card;
}

} // namespace

DashboardPage::DashboardPage(QWidget *parent) : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(tokens::gutter, tokens::large, tokens::gutter, tokens::large);
    layout->setSpacing(0);

    auto *banner = new Banner;
    theme::addPanelShadow(banner);
    m_banner=banner;
    layout->addWidget(banner, 1);
    m_activity=new QScrollArea;
    m_activity->setWidgetResizable(true);
    m_activity->setFrameShape(QFrame::NoFrame);
    m_activity->hide();
    layout->addWidget(m_activity,1);
    layout->addSpacing(tokens::large);
    connect(banner, &Banner::informationRequested, this, &DashboardPage::informationRequested);

    auto *heading = new QHBoxLayout;
    heading->addWidget(theme::label("票务概览", "heading"));
    m_show=new QPushButton("经营动态");
    m_show->setObjectName("activity");
    m_show->setProperty("role","outline");
    m_show->setCheckable(true);
    m_show->hide();
    heading->addSpacing(tokens::medium);
    heading->addWidget(m_show);
    heading->addStretch();
    m_overview=theme::label("统计尚未接入", "chip");
    m_overview->setObjectName("overview");
    heading->addWidget(m_overview);
    layout->addLayout(heading);
    layout->addSpacing(tokens::gap);

    auto *grid = new QGridLayout;
    grid->setSpacing(tokens::gap);
    constexpr int columns = 3;
    for (int i = 0; i < static_cast<int>(metrics.size()); ++i) {
        auto *card=emptyCard(metrics[i]);
        m_values.append(card->findChild<QLabel *>("metricValue"));
        grid->addWidget(card, i / columns, i % columns);
        grid->setColumnStretch(i % columns, 1);
    }
    layout->addLayout(grid, 1);
}

// 定时入口只比较修订与本地业务日期；重新加载可能保留原修订，需要显式刷新。
void DashboardPage::refresh(ApplicationController &app,bool force)
{
    if (m_revision<0) {
        m_show->show();
        connect(m_show,&QPushButton::toggled,this,[this,&app](bool enabled){
            m_banner->setVisible(!enabled);m_activity->setVisible(enabled);
            m_show->setText(enabled?"返回概览":"经营动态");
            if (enabled) activity(app);
            else if (auto *old=m_activity->takeWidget()) old->deleteLater();
        });
    }
    const auto day=stats::day(app.now());
    if (!force && m_day==day && m_revision==app.revision()) return;
    m_day=day;
    m_revision=app.revision();
    if (m_show->isChecked()) activity(app);
    StatisticsSnapshot snapshot;
    stats::Overview overview;
    auto status=app.statisticsSnapshot(snapshot);
    if (status.ok()) status=StatisticsService::getOverview(snapshot,overview);
    QStringList numbers;
    if (!status.ok()) {
        m_overview->setText(status.code==ServiceResult::Code::NotFound?"数据未初始化":"统计不可用，请检查业务数据");
    } else {
        numbers={QString::number(overview.trains),QString::number(overview.active),QString::number(overview.todaySold),
            QString::number(overview.waiting),QString::number(overview.todayRefunded),statText::money(overview.todayNet).remove("¥")};
        QString label=app.isDemo()?"课程模拟   ·   ":"";
        if (!overview.todayNet) {
            numbers[4]="—";
            label+="历史退款缺少凭证，退票量与净额待核对";
        } else if (snapshot.orders.isEmpty() && snapshot.waits.isEmpty()) label+="暂无票务记录";
        else label+="累计原始销售额   "+statText::money(overview.sales);
        if (m_overview->text()!=label) theme::reveal(m_overview,app.settings().animationEnabled);
        m_overview->setText(label);
    }
    m_overview->setToolTip(status.message);
    for (int i=0;i<m_values.size();++i) {
        auto *v=m_values.at(i);
        auto value=numbers.value(i,"—");
        v->setText(value);
        v->setAccessibleName(value);
        v->parentWidget()->setAccessibleName(QString(metrics[i].title)+"  "+value);
    }
}
} // namespace rail::ui
