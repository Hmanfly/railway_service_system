// 实线是乘车段，琥珀色虚线是换车等待。关闭动效只停用光点，仍保留所有时间和票价。
#include "ui/widgets/RouteTimeline.h"
#include "ui/Theme.h"
#include "ui/widgets/JourneyScale.h"
#include "../dialogs/TicketText.h"
#include <QGridLayout>
#include <QLabel>
#include <QPainter>
#include <QTimer>

namespace rail::ui {
namespace {
const char *color(int i)
{
    return i % 2 == 0 ? tokens::cyan : tokens::violet;
}
QString clockText(const QDateTime &time)
{
    return time.toString(time.time().msec() ? "HH:mm:ss.zzz" : time.time().second() ? "HH:mm:ss" : "HH:mm");
}
} // namespace

RouteTimeline::RouteTimeline(const TransferRoute &route, bool animate, QWidget *parent)
    : QWidget(parent), m_grid(new QGridLayout(this))
{
    setObjectName("routeTimeline");
    m_grid->setContentsMargins(20, 10, 20, 12);
    m_grid->setHorizontalSpacing(12);
    m_grid->setVerticalSpacing(3);
    m_grid->setColumnMinimumWidth(1, 28);
    m_grid->setColumnStretch(2, 1);
    m_grid->setSizeConstraint(QLayout::SetMinimumSize);
    const auto &legs = route.itinerary.legs;
    if (legs.isEmpty()) return;
    const int offset = legs.first().departureTime.offsetFromUtc();
    for (const auto &leg : legs) {
        if (leg.departureTime.offsetFromUtc() != offset || leg.arrivalTime.offsetFromUtc() != offset)
            m_showOffsets = true;
    }
    for (int i = 0; i < route.itinerary.legs.size(); ++i)
        addRide(route, i);
    durationSummary(route.itinerary);
    if (animate) {
        m_timer = new QTimer(this);
        m_timer->setObjectName("routeMotion");
        m_timer->setInterval(40);
        connect(m_timer, &QTimer::timeout, this, [this] {
            m_tick = (m_tick + 1) % 70;
            update();
        });
    }
}

void RouteTimeline::station(int row, const QDateTime &time, const QString &name, const QString &tag)
{
    auto *clock = theme::label(clockText(time), "time");
    auto *date = theme::label(time.toString("yyyy-MM-dd"), "caption");
    clock->setToolTip(time.toString(Qt::ISODateWithMs));
    auto *block = new QVBoxLayout;
    block->setSpacing(0);
    block->addWidget(clock);
    block->addWidget(date);
    if (m_showOffsets) block->addWidget(theme::label(time.toString("ttt"), "caption"));
    m_grid->addLayout(block, row, 0);
    auto *stationName = theme::label(name, "time");
    m_grid->addWidget(stationName, row, 2);
    m_grid->addWidget(theme::label(tag, "caption"), row, 3, Qt::AlignRight);
    m_grid->setRowMinimumHeight(row, 43);
    m_stops.append(stationName);
}

void RouteTimeline::addRide(const TransferRoute &route, int index)
{
    const auto &trip = route.itinerary;
    const auto &leg = trip.legs.at(index);
    const int row = 2 + index * 4;
    if (index > 0) {
        const auto wait = trip.legs.at(index - 1).arrivalTime.msecsTo(leg.departureTime);
        auto *change = theme::label("站内换乘    ·    等候 " + ticket::elapsed(wait), "connection");
        change->setObjectName("transferWait");
        m_grid->addWidget(change, row - 1, 2, 1, 2);
    }
    station(row, leg.departureTime, leg.fromStation, index ? "换乘出发" : "出发");
    station(row + 2, leg.arrivalTime, leg.toStation, index == trip.transferCount ? "到达" : "换乘到站");
    auto *ride = new QHBoxLayout;
    ride->setSpacing(8);
    auto *train = theme::label(route.trainNumbers.at(index), "time");
    train->setStyleSheet(QString("color: %1").arg(color(index)));
    train->setToolTip(leg.trainRunID);
    ride->addWidget(train);
    ride->addWidget(theme::label("行驶 " + ticket::elapsed(leg.departureTime.msecsTo(leg.arrivalTime)), "caption"));
    ride->addStretch();
    const bool lack = route.legStatus.value(index) == RouteStatus::WAITLIST_REQUIRED;
    ride->addWidget(theme::label(QString(lack ? "缺票 · 余 %1 张" : "余 %1 张").arg(trip.availableSeatsByLeg.at(index)),
                                 lack ? "pending" : "status"));
    ride->addWidget(theme::label(ticket::money(leg.fare), "body"));
    m_grid->addLayout(ride, row + 1, 2, 1, 2);
    m_grid->setRowMinimumHeight(row + 1, 37);
}

// 用实耗时间按比例画乘车和等待，长时间跨日等候不会因站点行等距而被低估。
void RouteTimeline::durationSummary(const ItineraryResult &trip)
{
    const auto &legs = trip.legs;
    const auto total = legs.first().departureTime.msecsTo(legs.last().arrivalTime);
    qint64 riding = 0;
    for (const auto &leg : legs) riding += leg.departureTime.msecsTo(leg.arrivalTime);

    const int row = m_grid->rowCount();
    m_grid->setRowMinimumHeight(row, 5);
    m_grid->setRowStretch(row, 1);
    auto *legend = new QHBoxLayout;
    legend->setSpacing(16);
    legend->addWidget(theme::label("全程 " + ticket::elapsed(total), "time"));
    legend->addStretch();
    legend->addWidget(theme::label("乘车 " + ticket::elapsed(riding), "current"));
    auto *waiting = theme::label("等候 " + ticket::elapsed(total - riding), "body");
    waiting->setObjectName("totalWait");
    waiting->setStyleSheet(QString("color: %1").arg(tokens::warning));
    legend->addWidget(waiting);
    m_grid->addLayout(legend, 0, 0, 1, 4);
    m_grid->addWidget(new JourneyScale(trip), 1, 0, 1, 4);
}

// 取站点行的实际中心作端点。各段长度仅用于排版，光点表达方向，不代表实时进度。
void RouteTimeline::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if (m_stops.isEmpty()) return;
    const int x = m_stops.first()->geometry().left() - 25;
    int previous = 0;
    for (int i = 0; i < m_stops.size(); ++i) {
        const int y = m_stops.at(i)->geometry().center().y();
        const bool change = i > 0 && i % 2 == 0;
        QColor accent(color(i / 2));
        if (i > 0) {
            p.setPen(change ? QPen(QColor(tokens::warning), 2, Qt::DashLine) : QPen(accent, 3));
            p.drawLine(x, previous + 8, x, y - 8);
            if (!change && m_timer) {
                const QPointF point(x, previous + 10 + (y - previous - 20) * m_tick / 70.0);
                p.setPen(Qt::NoPen);
                accent.setAlpha(60);
                p.setBrush(accent);
                p.drawEllipse(point, 9, 9);
                accent.setAlpha(255);
                p.setBrush(tokens::text);
                p.drawEllipse(point, 3, 3);
            }
        }
        p.setPen(QPen(accent, 2));
        p.setBrush(tokens::panel);
        p.drawEllipse(QPoint(x, y), 7, 7);
        p.setBrush(i == 0 || i == m_stops.size() - 1 ? accent : QColor(tokens::warning));
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPoint(x, y), 3, 3);
        previous = y;
    }
}

void RouteTimeline::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    if (m_timer) m_timer->start();
}

void RouteTimeline::hideEvent(QHideEvent *event)
{
    if (m_timer) m_timer->stop();
    QWidget::hideEvent(event);
}
} // namespace rail::ui
