// 选中段使用青色连线与实心节点，上下车站另加外环，按面板宽度分配站名空间。
#include "ui/widgets/IntervalStrip.h"
#include "ui/DesignTokens.h"

#include <QPainter>

namespace rail::ui {

IntervalStrip::IntervalStrip(QWidget *parent) : QWidget(parent)
{
    setFixedHeight(78);
}

void IntervalStrip::setInterval(const QStringList &stations, int from, int to)
{
    m_stations = stations;
    m_from = from;
    m_to = to;
    setAccessibleName(stations.join(" → "));
    setToolTip(accessibleName());
    update();
}

void IntervalStrip::paintEvent(QPaintEvent *)
{
    if (m_stations.size() < 2 || m_from < 0 || m_from >= m_to || m_to >= m_stations.size())
        return;
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(tokens::panel));
    painter.drawRoundedRect(rect(), tokens::radius, tokens::radius);
    const int n = static_cast<int>(m_stations.size());
    const int step = width() / n;
    const int center = step / 2;
    const int y = 25;
    painter.setPen(QPen(QColor(tokens::outline), 4, Qt::SolidLine, Qt::RoundCap));
    painter.drawLine(center, y, center + (n - 1) * step, y);
    painter.setPen(QPen(QColor(tokens::cyan), 4, Qt::SolidLine, Qt::RoundCap));
    painter.drawLine(center + m_from * step, y, center + m_to * step, y);
    for (int i = 0; i < n; ++i) {
        const bool active = i >= m_from && i <= m_to;
        const QPoint point(center + i * step, y);
        const QColor color(active ? tokens::cyan : tokens::muted);
        if (i == m_from || i == m_to) {
            painter.setPen(QPen(color, 1.5));
            painter.setBrush(QColor(tokens::selected));
            painter.drawEllipse(point, 11, 11);
        }
        painter.setPen(QPen(QColor(tokens::panel), 2));
        painter.setBrush(color);
        painter.drawEllipse(point, 6, 6);
        painter.setPen(QColor(active ? tokens::text : tokens::secondary));
        painter.drawText(QRect(i * step, 40, step, 26), Qt::AlignCenter,
                         fontMetrics().elidedText(m_stations.at(i), Qt::ElideRight, step - 8));
    }
}

} // namespace rail::ui
