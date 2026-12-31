// 图层只读取已汇总结果。坐标映射允许浮点，资金加减全部保留整数分。
#include "ui/widgets/StatisticsChart.h"
#include "ui/StatisticsText.h"
#include "ui/DesignTokens.h"
#include <QMouseEvent>
#include <QPainter>
#include <QToolTip>
#include <QVariantAnimation>

namespace rail::ui {
using namespace tokens;
using namespace statText;
namespace {
const char *const series[]={blue,success,warning,error,cyan};
const QStringList labels={"原始销售","改签补款","改签退差","退票退款","净收入"};
using Amounts=std::array<std::optional<Money>,5>;
Amounts amounts(const stats::Flow &f) { return {f.sales,f.payments,f.differences,f.refunds,f.net}; }
}

StatisticsChart::StatisticsChart(Kind kind,bool animate):m_kind(kind)
{
    setObjectName(QStringList{"trend","waterfall","heatmap","rank","waits","trips"}.at(kind));
    setMinimumSize(kind==Trend || kind==Waterfall?520:460,252);
    setMouseTracking(true);
    if (!animate) return;
    auto *a=new QVariantAnimation(this);
    a->setObjectName("chartFade");
    a->setDuration(transitionMs);
    a->setStartValue(0.0);
    a->setEndValue(1.0);
    connect(a,&QVariantAnimation::valueChanged,this,[this](QVariant v){m_progress=v.toDouble(); update();});
    a->start(QAbstractAnimation::DeleteWhenStopped);
}

void StatisticsChart::showTrain(const stats::TrainUse &train)
{
    m_train=train;
    int w=116;
    for (const auto &i:train.intervals)
        w=qMax(w,fontMetrics().horizontalAdvance(i.from+" → "+i.to)+18);
    setMinimumSize(qMax(460,180+w*int(train.intervals.size())),qMax(220,96+26*int(train.seats)));
    update();
}
void StatisticsChart::showRanks(const stats::Ranks &r) {m_ranks=r.mid(0,10); update();}
void StatisticsChart::showWaits(const stats::WaitStats &w) {m_waits=w; update();}
void StatisticsChart::showTrips(const stats::JourneyStats &t) {m_trips=t; update();}
void StatisticsChart::showFinance(const stats::Finance &f) {m_finance=f; update();}

void StatisticsChart::zone(QRectF area,QString hint,int index)
{
    QPainterPath shape;
    shape.addRect(area);
    m_zones.append({shape,hint,index});
}

void StatisticsChart::mouseMoveEvent(QMouseEvent *e)
{
    for (const auto &z:m_zones) if (z.shape.contains(e->position())) {
        setCursor(z.index>=0?Qt::PointingHandCursor:Qt::CrossCursor);
        setToolTip(z.hint);
        QToolTip::showText(e->globalPosition().toPoint(),z.hint.toHtmlEscaped().replace("\n","<br>"),this);
        return;
    }
    leaveEvent(nullptr);
}

void StatisticsChart::leaveEvent(QEvent *)
{
    unsetCursor();
    setToolTip({});
    QToolTip::hideText();
}

void StatisticsChart::mousePressEvent(QMouseEvent *e)
{
    if (e->button()!=Qt::LeftButton) return;
    for (const auto &z:m_zones) if (z.index>=0 && z.shape.contains(e->position())) {
        if (m_kind==Trend) {m_on[z.index]=!m_on[z.index]; update();}
        emit selected(z.index);
        return;
    }
}

void StatisticsChart::text(QPainter &p,QRectF box,QString value,const char *color,int align)
{
    p.setPen(QColor(color));
    p.drawText(box,align,p.fontMetrics().elidedText(value,Qt::ElideRight,int(box.width())));
}

void StatisticsChart::empty(QPainter &p,QString reason) { text(p,rect(),reason,secondary); }

void StatisticsChart::paintEvent(QPaintEvent *)
{
    m_zones.clear();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    auto f=font();
    f.setPixelSize(13);
    p.setFont(f);
    p.setOpacity(.4+.6*m_progress);
    switch (m_kind) {
    case Trend: trend(p); break;
    case Waterfall: waterfall(p); break;
    case Heatmap: heatmap(p); break;
    case Ranking: ranking(p); break;
    case Waits: donut(p); break;
    case Trips: trips(p); break;
    }
}

void StatisticsChart::trend(QPainter &p)
{
    const auto &rows=m_finance.trends;
    if (rows.isEmpty()) return empty(p);
    for (int i=0;i<5;++i) {
        QRectF box(i*width()/5.,0,width()/5.,26);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(m_on[i]?series[i]:muted));
        p.drawEllipse(box.topLeft()+QPointF(9,13),4,4);
        text(p,box.adjusted(21,0,0,0),labels[i],m_on[i]?tokens::text:muted,Qt::AlignVCenter|Qt::AlignLeft);
        zone(box,"切换"+labels[i],i);
    }
    double lo=0,hi=0;
    bool any=false;
    for (const auto &row:rows) {
        const auto values=amounts(row);
        for (int i=0;i<5;++i) if (m_on[i] && values[i]) {
            any=true;
            lo=qMin(lo,double(*values[i]));
            hi=qMax(hi,double(*values[i]));
        }
    }
    if (!any) return empty(p,"请开启有数据的系列");
    if (lo==hi) hi=100;
    const QRectF plot(88,48,width()-109,height()-85);
    auto y=[&](double v){return plot.bottom()-plot.height()*(v-lo)/(hi-lo);};
    for (int i=0;i<=4;++i) {
        auto v=hi-(hi-lo)*i/4;
        p.setPen(QColor(outline));
        p.drawLine(QPointF(plot.left(),y(v)),QPointF(plot.right(),y(v)));
        text(p,{0,y(v)-10,80,20},QString::number(v/100,'g',5),secondary,Qt::AlignRight|Qt::AlignVCenter);
    }
    p.setPen(QColor(muted));
    p.drawLine(QPointF(plot.left(),y(0)),QPointF(plot.right(),y(0)));
    std::array<QPolygonF,5> points;
    const int n=int(rows.size());
    const double dx=plot.width()/n;
    int j=0;
    double next=0;
    for (auto it=rows.cbegin();it!=rows.cend();++it,++j) {
        double x=plot.left()+(j+.5)*dx;
        auto values=amounts(it.value());
        auto hint=it.key().toString(Qt::ISODate);
        for (int i=0;i<5;++i) {
            hint+="\n"+labels[i]+"  "+money(values[i]);
            if (m_on[i] && values[i]) points[i].append({x,y(*values[i])});
        }
        zone({x-dx/2,plot.top()-6,dx,plot.height()+32},hint);
        if (x>=next && (j==n-1 || (n-1-j)*dx>=62)) {
            text(p,{x-36,plot.bottom()+7,72,24},it.key().toString("yy/MM/dd"),secondary);
            next=x+68;
        }
    }
    p.setClipRect(plot.adjusted(-6,-6,6,6));
    for (int i=0;i<5;++i) {
        auto &line=points[i];
        if (line.isEmpty()) continue;
        if (i==4 && line.size()>1) {
            QPolygonF area=line;
            area<<QPointF(line.last().x(),y(0))<<QPointF(line.first().x(),y(0));
            QLinearGradient glow(plot.topLeft(),plot.bottomLeft());
            glow.setColorAt(0,QColor("#4236D9FF")); glow.setColorAt(1,Qt::transparent);
            p.setPen(Qt::NoPen); p.setBrush(glow); p.drawPolygon(area);
        }
        p.setPen(QPen(QColor(series[i]),i==4?3:2));
        p.setBrush(QColor(panel));
        p.drawPolyline(line);
        if (dx>15) for (auto pt:line) p.drawEllipse(pt,3,3);
    }
}

void StatisticsChart::waterfall(QPainter &p)
{
    auto &f=m_finance;
    if (!f.net) return empty(p,"退款凭证不完整，无法绘制累计净额");
    if (f.trends.isEmpty()) return empty(p);
    // 各中间柱从前一根的终点起画，最后一根回到零基线，负净额可以向下延伸。
    const Money delta[]={f.sales,f.payments,-f.differences,-f.refunds,*f.net};
    const double top=qMax<Money>(1,f.sales+f.payments), bottom=qMin<Money>(0,*f.net);
    auto y=[&](Money v){return 39+(height()-112)*(top-double(v))/(top-bottom);};
    const double w=width()/5.;
    Money total=0;
    p.setPen(QColor(muted));
    p.drawLine(QPointF(0,y(0)),QPointF(width(),y(0)));
    for (int i=0;i<5;++i) {
        if (i==4) total=0;
        double a=y(total);
        total+=delta[i];
        double b=y(total),x=i*w;
        if (i<4) {
            p.setPen(QPen(QColor(secondary),1,Qt::DashLine));
            p.drawLine(QPointF(x+w*.8,b),QPointF(x+w*1.2,b));
        }
        QLinearGradient fill(x,a,x,b);
        fill.setColorAt(0,QColor(series[i]).darker(155)); fill.setColorAt(1,QColor(series[i]));
        p.fillRect(QRectF(x+w*.19,qMin(a,b),w*.62,qAbs(a-b)),fill);
        auto amount=money(delta[i]);
        text(p,{x,qMin(a,b)-26,w,24},amount,tokens::text);
        text(p,{x,height()-62.,w,24},labels[i],series[i]);
        zone({x,0,w,double(height())},labels[i]+"  "+amount+"\n累计  "+money(total));
    }
}
}
