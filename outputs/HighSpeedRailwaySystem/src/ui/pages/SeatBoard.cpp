// 运行日期属于整趟车，车票日期由实际上车站决定。每次操作前重新获取报价。
#include "ui/pages/SeatBoard.h"
#include "infrastructure/ApplicationController.h"
#include "services/OrderRules.h"
#include "services/DeadlineService.h"
#include <QTimer>
#include "ui/Theme.h"
#include "ui/dialogs/SeatInventoryDialog.h"
#include "ui/dialogs/BookingDialog.h"
#include "ui/dialogs/WaitRequestDialog.h"
#include "ui/dialogs/WaitlistDialog.h"
#include "../dialogs/TicketText.h"
#include <QComboBox>
#include <QLabel>
#include <QMap>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

namespace rail::ui {
SeatBoard::SeatBoard(ApplicationController &app, QWidget *parent)
    : QDialog(parent), m_app(app), m_day(new QComboBox), m_run(new QComboBox),
      m_count(new QSpinBox), m_amount(theme::label({}, "current")),
      m_buy(new QPushButton("选座购票")), m_wait(new QPushButton("申请候补")), m_body(new QVBoxLayout)
{
    m_cutoff = new QTimer(this);
    m_cutoff->setSingleShot(true);
    connect(m_cutoff, &QTimer::timeout, this, [this]{ TransferRoute route; quote(route); });
    setObjectName("seatBoard");
    setWindowTitle("班次与选座");
    auto *root = new QVBoxLayout(this);
    m_body->setContentsMargins(0,0,0,0);
    auto *row = new QHBoxLayout;
    root->addLayout(row);
    row->addWidget(theme::label("始发日期", "secondary"));
    row->addWidget(m_day);
    m_day->setObjectName("boardDay");
    m_run->setObjectName("boardRun");
    m_run->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    row->addWidget(m_run, 1);
    row->addWidget(theme::label("人数", "secondary"));
    m_count->setObjectName("boardCount");
    m_count->setRange(1, orders::maxPassengers);
    row->addWidget(m_count);
    root->addLayout(m_body, 1);
    auto *bar = new QHBoxLayout;
    bar->addWidget(m_amount, 1);
    m_amount->setWordWrap(true);
    m_amount->setObjectName("boardAmount");
    m_buy->setObjectName("boardBuy");
    m_buy->setProperty("role", "primary");
    m_wait->setObjectName("boardWait");
    bar->addWidget(m_wait);
    bar->addWidget(m_buy);
    root->addLayout(bar);
    connect(m_day, &QComboBox::currentIndexChanged, this, &SeatBoard::populateRuns);
    connect(m_run, &QComboBox::currentIndexChanged, this, &SeatBoard::showRun);
    connect(m_count, &QSpinBox::valueChanged, this, [this]{ TransferRoute route; quote(route); });
    connect(m_buy, &QPushButton::clicked, this, [this]{ submit(false); });
    connect(m_wait, &QPushButton::clicked, this, [this]{ submit(true); });
    connect(&app, &ApplicationController::plansChanged, this, &SeatBoard::reload);
    connect(&app, &ApplicationController::preferencesChanged, this, [this]{ TransferRoute route; quote(route); });
    reload();
}

void SeatBoard::reload()
{
    QSignalBlocker block(m_day);
    const auto previous = m_day->currentData();
    QMap<QDate,int> dates;
    for (const auto &run : m_app.admin().list()) ++dates[run.serviceDate];
    m_day->clear();
    for (auto it = dates.cbegin(); it != dates.cend(); ++it)
        m_day->addItem(it.key().toString(Qt::ISODate) + QString("  ·  %1 趟").arg(it.value()), it.key());
    const int index = m_day->findData(previous);
    m_day->setCurrentIndex(index >= 0 ? index : m_day->findData(m_app.suggestedQuery().serviceDate));
    populateRuns();
}

void SeatBoard::populateRuns()
{
    QSignalBlocker block(m_run);
    const auto previous = m_run->currentData();
    m_run->clear();
    AdminFilter filter;
    filter.day = m_day->currentData().toDate();
    for (const auto &run : m_app.admin().list(filter)) {
        const auto &start = run.stations.first();
        const auto &end = run.stations.last();
        m_run->addItem(QString("%1     %2 → %3    %4 – %5")
            .arg(run.trainNumber, start.stationName, end.stationName,
                 start.departureTime.toString("HH:mm"), end.arrivalTime.toString("MM-dd HH:mm")), run.runID);
    }
    m_run->setCurrentIndex(qMax(0, m_run->findData(previous)));
    showRun();
}

void SeatBoard::showRun()
{
    delete m_view;
    m_view = nullptr;
    m_buy->setEnabled(false);
    m_wait->setEnabled(false);
    const auto id = m_run->currentData().toString();
    const auto runs = m_app.admin().list();
    m_amount->setText("暂无可选班次，请前往车次管理。");
    for (const auto &run : runs) {
        if (run.runID != id) continue;
        SeatInventoryView view;
        auto status = m_app.inventory(id, 0, int(run.stations.size()) - 1,
                                      run.segmentFares.first().firstKey(), view);
        if (!status.ok()) { m_amount->setText(status.message); return; }
        m_view = new SeatInventoryDialog(m_app, view, this);
        m_view->setWindowFlags(Qt::Widget);
        m_view->setMinimumSize(0,0);
        m_view->layout()->setContentsMargins(0, 4, 0, 4);
        m_view->layout()->setSpacing(8);
        m_view->findChild<QPushButton *>("returnFromInventory")->hide();
        m_body->addWidget(m_view);
        connect(m_view, &SeatInventoryDialog::intervalChanged, this, [this]{ TransferRoute route; quote(route); });
        TransferRoute route;
        quote(route);
        return;
    }
}

bool SeatBoard::quote(TransferRoute &route)
{
    m_cutoff->stop();
    if (!m_view) return false;
    const auto status = m_view->offer(m_count->value(), route);
    const bool available = status.ok() && route.status == RouteStatus::AVAILABLE;
    m_buy->setEnabled(available);
    m_wait->setEnabled(status.ok() && m_app.schedulerStatus().ok());
    m_wait->setToolTip("余票不足或座位偏好无法满足时可提交候补");
    if (!status.ok()) { m_amount->setText(status.message); return false; }
    const auto &edge = route.itinerary.legs.first();
    const auto cutoff = DeadlineService::departureCutoff(edge.departureTime, m_app.settings());
    m_cutoff->start(int(qBound(1LL, m_app.now().msecsTo(cutoff), 3600000LL)));
    m_amount->setText(QString("%1 → %2    ·    %3 人合计 %4    %5")
        .arg(edge.departureTime.toString("MM-dd HH:mm"), edge.arrivalTime.toString("MM-dd HH:mm"))
        .arg(route.passengerCount).arg(ticket::money(route.groupFare), available ? "" : "余票不足"));
    return true;
}

void SeatBoard::submit(bool wait)
{
    TransferRoute route;
    if (!quote(route)) return;
    if (wait) {
        WaitRequestDialog dialog(m_app, route, this);
        if (dialog.exec() == QDialog::Accepted) WaitlistDialog(m_app, this, dialog.waitID()).exec();
    } else if (route.status == RouteStatus::AVAILABLE) {
        BookingDialog(m_app, route, this).exec();
    }
    if (m_view) m_view->refresh();
}
} // namespace rail::ui
