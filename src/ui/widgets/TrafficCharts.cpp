// 横轴始终来自当前运行实例；每一格映射一个物理座位的一段实际占用。
#include "ui/widgets/StatisticsChart.h"
#include "ui/StatisticsText.h"
#include "ui/DesignTokens.h"
#include <QPainter>

namespace rail::ui {
using namespace tokens;
using namespace statText;
void StatisticsChart::heatmap(QPainter &p)
{
    auto &t=m_train;
    if (t.intervals.isEmpty() || !t.seats) return empty(p,"该范围没有对应席别的物理座位");
    double w=(width()-176.)/t.intervals.size();
    int y=85;
    for (const auto &v:t.views) for (const auto &s:v.rows) {
        text(p,{0,double(y),167,24},QString("%1  %2车  %3").arg(stats::className(v.seatClass)).arg(s.carriageNumber).arg(s.seatID),
             secondary,Qt::AlignVCenter|Qt::AlignRight);
        y+=26;
    }
    for (int i=0;i<t.intervals.size();++i) {
        const auto &item=t.intervals.at(i);
        const auto name=item.from+" → "+item.to;
        const double x=176+i*w;
        auto occupancy=rate(item.occupied,item.capacity);
        const auto color=item.occupied*4>=item.capacity*3?warning:cyan;
        text(p,{x,0,w,24},name,tokens::text);
        text(p,{x,25,w,24},occupancy,color);
        text(p,{x,48,w,24},QString("可用 %1 / %2").arg(item.available()).arg(item.capacity),secondary);
        QString hint=name+"   "+occupancy+"   点击查看库存";
        zone({x,0,w,82},hint,i);
        y=85;
        for (const auto &v:t.views) for (const auto &s:v.rows) {
            bool taken=s.owners.at(i)!=0;
            QRectF box(x+3,y+1.,w-6,22);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(taken?color:hovered));
            p.drawRoundedRect(box,4,4);
            auto label=taken?"占用":"空闲";
            text(p,box,label,taken?background:secondary);
            zone(box,hint+"\n"+s.seatID+"   "+label,i);
            y+=26;
        }
    }
}

void StatisticsChart::ranking(QPainter &p)
{
    if (m_ranks.isEmpty()) return empty(p);
    double step=qMin(47.,height()/double(m_ranks.size()));
    auto magnitude=[](auto &r){return r.capacity?double(r.value)/r.capacity:double(r.value);};
    double scale=m_ranks.first().capacity?1:qMax(1.,magnitude(m_ranks.first()));
    for (int i=0;i<m_ranks.size();++i) {
        auto &r=m_ranks.at(i);
        double y=i*step;
        auto label=QString("%1    %2").arg(i+1,2,10,QChar('0')).arg(r.label);
        auto value=r.capacity?rate(r.value,r.capacity):QString::number(r.value);
        double left=width()*.43;
        text(p,{0,y,left-15,step},label,tokens::text,Qt::AlignVCenter|Qt::AlignLeft);
        text(p,{width()-84.,y,84,step},value,cyan);
        QRectF box(left,y+step/2-5,width()-left-86,10);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(hovered)); p.drawRoundedRect(box,5,5);
        QLinearGradient fill(box.topLeft(),box.topRight());
        fill.setColorAt(0,QColor(blue)); fill.setColorAt(1,QColor(cyan));
        box.setWidth(box.width()*magnitude(r)/scale);
        p.setBrush(fill); p.drawRoundedRect(box,5,5);
        zone({0,y,double(width()),step},label+"   "+value,r.runID.isEmpty()?-1:i);
    }
}

void StatisticsChart::donut(QPainter &p)
{
    const auto &w=m_waits;
    if (!w.total) return empty(p,"暂无候补申请");
    const qint64 counts[]={w.waiting,w.fulfilled,w.cancelled,w.expired,w.failed};
    const char *colors[]={cyan,success,muted,warning,error};
    double size=qMin(width()*.44,height()-28.);
    QRectF circle(10,(height()-size)/2,size,size);
    double start=90;
    for (int i=0;i<5;++i) {
        auto angle=360.*counts[i]/w.total;
        QString label=QString("%1     %2     %3").arg(states[i]).arg(counts[i]).arg(rate(counts[i],w.total));
        if (counts[i]) {
            QPainterPath ring;
            ring.moveTo(circle.center()); ring.arcTo(circle,start,-angle); ring.closeSubpath();
            QPainterPath hole;
            hole.addEllipse(circle.center(),size*.38,size*.38);
            ring=ring.subtracted(hole);
            p.fillPath(ring,QColor(colors[i]));
            m_zones.append({ring,label,i});
        }
        start-=angle;
        QRectF row(width()*.51,(height()-200)/2.+i*40,width()*.49,40);
        text(p,row,"●   "+label,colors[i],Qt::AlignLeft|Qt::AlignVCenter);
        zone(row,label,i);
    }
    text(p,circle.translated(0,-14),"全部申请",secondary);
    text(p,circle.translated(0,14),QString::number(w.total),tokens::text);
}

void StatisticsChart::trips(QPainter &p)
{
    qint64 max=0;
    for (auto v:m_trips.counts) max=qMax(max,v);
    if (!max) return empty(p);
    const double step=width()/4.;
    for (int i=0;i<4;++i) {
        double h=(height()-80.)*m_trips.counts[i]/max;
        double y=height()-40.-h;
        p.fillRect(QRectF(step*(i+.22),y,step*.56,h),QColor(i?violet:cyan));
        text(p,{step*i,y-32,step,30},QString::number(m_trips.counts[i]),tokens::text);
        text(p,{step*i,height()-37.,step,30},statText::trips[i],secondary);
        zone({step*i,0,step,double(height())},statText::trips[i]+QString("  %1 单").arg(m_trips.counts[i]),i);
    }
}
}
