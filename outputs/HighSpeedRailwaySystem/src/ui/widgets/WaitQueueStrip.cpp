// 每一步直接引用 SeatAllocator 产生的真实尝试。定时器只移动展示游标，不改变任何业务值。
#include "ui/widgets/WaitQueueStrip.h"
#include "ui/DesignTokens.h"
#include <QPainter>

namespace rail::ui {
WaitQueueStrip::WaitQueueStrip(QWidget *parent) : QWidget(parent)
{
    setObjectName("waitStrip");
    setFixedHeight(78);
    m_playback.setInterval(1450);
    connect(&m_playback, &QTimer::timeout, this, &WaitQueueStrip::advance);
}

void WaitQueueStrip::display(const QVector<WaitOrder> &active, const ScanReport &scan, bool animate, int pending)
{
    m_playback.stop();
    m_active.clear();
    for (const auto &w : active) m_active.append({w.sequenceNumber, w.ticketCount, w.waitID, {}, {}, {}});
    m_scan = scan;
    m_pending = pending;
    m_cursor = -1;
    if (animate && !scan.attempts.isEmpty() && !pending) {
        m_playback.start();
        advance();
    } else {
        update();
        emit stepChanged({});
    }
}

void WaitQueueStrip::advance()
{
    if (++m_cursor >= m_scan.attempts.size()) {
        m_playback.stop();
        m_cursor = -1;
        emit stepChanged({});
    } else {
        const auto &a = m_scan.attempts.at(m_cursor);
        emit stepChanged(QString("扫描回放   #%1    %2    ·    %3").arg(a.sequence).arg(a.steps.join("   /   "), a.result));
    }
    update();
}

void WaitQueueStrip::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(tokens::sidebar));
    p.drawRoundedRect(rect(), 14, 14);
    const auto &nodes = m_cursor < 0 ? m_active : m_scan.attempts;
    const int count = int(nodes.size());
    const int capacity = qMax(1, (width() - 220) / 135);
    const int start = qBound(0, m_cursor - capacity / 2, qMax(count - capacity, 0));
    const int shown = qMin(capacity, count);
    const int step = qMin(185, (width() - 208) / qMax(1, shown));
    const int left = (width() - step * shown) / 2;
    const QColor accent(m_pending ? tokens::warning : tokens::cyan);
    if (!count) {
        p.setPen(accent);
        p.drawText(rect(), Qt::AlignCenter, "HEAD     ──────     暂无排队乘客     ──────     TAIL");
        return;
    }
    p.setPen(QPen(accent, 1.5));
    p.drawLine(left - 14, 39, width() - left + 14, 39);
    p.drawText(QRect(left - 100, 0, 80, 78), Qt::AlignCenter, start ? "···" : "HEAD");
    p.drawText(QRect(width() - left + 18, 0, 80, 78), Qt::AlignCenter, start + shown < count ? "···" : "TAIL");
    for (int i = 0; i < shown; ++i) {
        const auto &node = nodes.at(start + i);
        const bool focus = m_cursor == start + i;
        const QRect box(left + step * i + 10, 11, step - 26, 56);
        p.setBrush(QColor(focus ? tokens::hovered : tokens::selected));
        p.setPen(QPen(focus ? QColor(tokens::warning) : accent, focus ? 2 : 1));
        p.drawRoundedRect(box, 10, 10);
        p.drawText(box, Qt::AlignCenter, QString("#%1\n%2 人").arg(node.sequence, 3, 10, QChar('0')).arg(node.people));
        p.setPen(accent);
        p.drawLine(box.right() + 11, 35, box.right() + 17, 39);
        p.drawLine(box.right() + 11, 43, box.right() + 17, 39);
    }
}
} // namespace rail::ui
