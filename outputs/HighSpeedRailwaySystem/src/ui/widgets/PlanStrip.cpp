// 所有时间均取完整 QDateTime。动画只驱动光点，不触发查询或票务交易。
#include "ui/widgets/PlanStrip.h"
#include "ui/DesignTokens.h"
#include "../dialogs/TicketText.h"
#include <QPainter>
#include <QMouseEvent>
#include <QVariantAnimation>
namespace rail::ui {
using namespace tokens;
PlanStrip::PlanStrip(bool animated)
{
    setMouseTracking(true);
    setCursor(Qt::PointingHandCursor);
    setMinimumHeight(104);
    if (!animated) return;
    auto *pulse=new QVariantAnimation(this);
    pulse->setStartValue(0.);
    pulse->setEndValue(1.);
    pulse->setDuration(4600);
    pulse->setLoopCount(-1);
    connect(pulse,&QVariantAnimation::valueChanged,this,[this](QVariant v){
        m_phase=v.toDouble(); if (isVisible()) update();
    });
    pulse->start();
}
void PlanStrip::fit()
{
    setMinimumWidth(22+int(m_nodes.size())*(m_cars?142:185));
    update();
}
void PlanStrip::route(const Train &t)
{
    m_nodes.clear();
    m_cars=false;
    for (int i=0;i<t.stations.size();++i) {
        auto &s=t.stations.at(i);
        auto time=s.departureTime.isValid()?s.departureTime:s.arrivalTime;
        auto sub=time.toString("MM-dd HH:mm");
        auto info=s.stationName+"   到 "+s.arrivalTime.toString(Qt::ISODate)+"   发 "+s.departureTime.toString(Qt::ISODate);
        if (s.arrivalTime.isValid() && s.departureTime.isValid())
            sub+=QString("  停%1分").arg(s.arrivalTime.secsTo(s.departureTime)/60);
        if (i<t.segmentFares.size())
            for (auto [type,price]:t.segmentFares.at(i).asKeyValueRange())
                info+="\n至下站  "+ticket::type(type)+"  "+ticket::money(price);
        m_nodes.append({i,s.stationName,sub,info,QColor(i==0?cyan:i==t.stations.size()-1?success:blue)});
    }
    fit();
}
void PlanStrip::formation(const Train &t,int selected)
{
    m_cars=true;
    m_selected=selected;
    m_nodes.clear();
    QMap<int,QMap<SeatClass,int>> groups;
    for (const auto &seat:t.seats) ++groups[seat.carriageNumber][seat.seatClass];
    for (auto [id,counts]:groups.asKeyValueRange()) {
        int count=0;
        for (int amount:counts) count+=amount;
        auto type=counts.firstKey();
        QString name=counts.size()==1?ticket::type(type):"混合";
        auto title=QString("%1 车").arg(id,2,10,QChar('0'));
        auto info=QString("%1  ·  %2 席").arg(name).arg(count);
        m_nodes.append({id,title,info,title+"   "+info,QColor(type==SeatClass::Second?cyan:type==SeatClass::First?violet:warning)});
    }
    fit();
}
int PlanStrip::keyAt(int x) const
{
    if (m_nodes.isEmpty()) return -1;
    return qBound(0,int(double(x-16)*m_nodes.size()/(width()-20)),int(m_nodes.size())-1);
}
void PlanStrip::mouseMoveEvent(QMouseEvent *e)
{
    auto i=keyAt(int(e->position().x()));
    if (i>=0) setToolTip(m_nodes.at(i).info.toHtmlEscaped().replace("\n","<br>"));
}
void PlanStrip::mousePressEvent(QMouseEvent *e)
{
    auto i=keyAt(int(e->position().x()));
    if (i>=0 && e->button()==Qt::LeftButton) emit picked(m_nodes.at(i).key);
}
void PlanStrip::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(),QColor(panel));
    p.setPen(QColor(secondary));
    if (m_nodes.isEmpty()) {p.drawText(rect(),Qt::AlignCenter,m_cars?"添加车厢后查看编组":"请输入站点与到发时刻");return;}
    const double step=(width()-20.)/m_nodes.size(),start=16+step/2,mid=height()/2.;
    p.setPen(QPen(QColor(blue),2));
    p.drawLine(QPointF(m_cars?10.:start,mid),QPointF(start+(m_nodes.size()-1)*step,mid));
    if (m_cars) p.drawText(QRectF(0,mid-12,24,24),Qt::AlignCenter,"▶");
    for (int i=0;i<m_nodes.size();++i) {
        const auto &n=m_nodes.at(i);
        const auto x=start+i*step;
        auto label=[&](QString title,double top,const QColor &color){
            p.setPen(color);
            p.drawText(QRectF(x-step/2,top,step,24),Qt::AlignCenter,
                       p.fontMetrics().elidedText(title,Qt::ElideRight,int(step-6)));
        };
        p.setPen(QPen(n.color,2)); p.setBrush(QColor(selected));
        if (m_cars) {
            auto chosen=m_selected==n.key;
            if (chosen) p.setBrush(n.color);
            p.drawRoundedRect(QRectF(x-step*.41,mid-30,step*.82,45),10,10);
            label(n.title,mid-19,QColor(chosen?background:text));
        } else {
            const double distance=qAbs(m_phase*(m_nodes.size()-1)-i);
            const double radius=8+(m_phase>0?qMax(0.,1-distance*4)*4:0.);
            p.drawEllipse(QPointF(x,mid),radius,radius);
            label(n.title,mid-41,QColor(text));
        }
        label(n.sub,mid+18,m_cars?n.color:QColor(secondary));
    }
    if (!m_cars) {
        p.setPen(QColor(cyan));
        for (int i=1;i<m_nodes.size();++i)
            p.drawText(QRectF(start+(i-.5)*step-15,mid-15,30,27),Qt::AlignCenter,"▶");
        p.setBrush(QColor(cyan));
        p.drawEllipse(QPointF(start+m_phase*(m_nodes.size()-1)*step,mid),4,4);
    }
}
}
