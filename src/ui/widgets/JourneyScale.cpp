// 各个色段宽度与持续时间成正比。日界线统一使用首站偏移，悬停时显示每段的实际到发时刻。
#include "ui/widgets/JourneyScale.h"
#include "ui/DesignTokens.h"
#include <QHelpEvent>
#include <QPainter>
#include <QToolTip>

namespace rail::ui {
JourneyScale::JourneyScale(const ItineraryResult &trip,QWidget *parent)
    : QWidget(parent),m_first(trip.legs.first().departureTime),m_last(trip.legs.last().arrivalTime)
{
    setObjectName("journeyScale");
    setFixedHeight(44);
    setMinimumWidth(345);
    for (int i=0;i<trip.legs.size();++i) {
        const auto &e=trip.legs.at(i);
        if (i) m_periods.append({trip.legs.at(i-1).arrivalTime,e.departureTime,
                                e.fromStation+" 换乘",QColor(tokens::warning)});
        m_periods.append({e.departureTime,e.arrivalTime,e.fromStation+" → "+e.toStation,
                          QColor(i%2?tokens::violet:tokens::cyan)});
    }
}

double JourneyScale::fraction(const QDateTime &instant) const
{
    return double(m_first.msecsTo(instant))/m_first.msecsTo(m_last);
}

void JourneyScale::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    for (const auto &part:m_periods) {
        const int x=qRound(fraction(part.from)*width());
        p.fillRect(x,7,qRound(fraction(part.to)*width())-x,11,part.color);
    }
    auto font=p.font();
    font.setPixelSize(12);
    p.setFont(font);
    p.setPen(tokens::secondary);
    const auto labels=rect().adjusted(0,21,0,0);
    p.drawText(labels,Qt::AlignLeft,m_first.toString("MM-dd HH:mm"));
    p.drawText(labels,Qt::AlignRight,m_last.toString("MM-dd HH:mm"));
    auto midnight=m_first;
    midnight.setTime(QTime(0,0));
    int lastLabel=100;
    for (midnight=midnight.addDays(1);midnight.isValid() && midnight<m_last;midnight=midnight.addDays(1)) {
        int x=qRound(width()*fraction(midnight));
        p.setPen(QPen(QColor(tokens::text),2));
        p.drawLine(x,2,x,21);
        const int start=qBound(104,x-42,width()-192);
        if (start>=lastLabel) {
            p.drawText(start,21,90,22,Qt::AlignCenter,midnight.toString("MM-dd 00:00"));
            lastLabel=start+94;
        }
    }
}

bool JourneyScale::event(QEvent *event)
{
    if (event->type()!=QEvent::ToolTip) return QWidget::event(event);
    const auto *help=static_cast<QHelpEvent *>(event);
    const auto instant=m_first.addMSecs(qint64(double(help->x())/width()*m_first.msecsTo(m_last)));
    for (const auto &part:m_periods) {
        if (instant<part.from || instant>=part.to) continue;
        QToolTip::showText(help->globalPos(),part.name+"\n"+part.from.toString(Qt::ISODateWithMs)
                           +" → "+part.to.toString(Qt::ISODateWithMs),this);
        break;
    }
    return true;
}
} // namespace rail::ui
