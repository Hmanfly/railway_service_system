// 仅在独立课程临时目录重放业务，不编辑 JSON、不填充统计结果。
#include "infrastructure/ApplicationController.h"

namespace rail {
namespace {
BookingRequest trip(QString key,QStringList runs,int people,SeatClass type=SeatClass::Second)
{
    BookingRequest r;
    r.idempotencyKey="analytics-"+key;
    r.passengerCount=people;
    r.phoneNumber="13000000090";
    for (int i=1;i<=people;++i) r.passengerNames.append(QString("模拟旅客%1").arg(i));
    for (const auto &id:runs) {
        BookingLeg leg{"DEMO-"+id,0,runs.size()==1?4:1,QDate(2026,12,20),{}};
        leg.preference.seatClass=type;
        r.legs.append(leg);
    }
    return r;
}

ServiceResult move(ApplicationController &app,const Order &order,const BookingRequest &request)
{
    ChangeRequest change{order.orderID,request};
    ChangePreview preview;
    ChangeRecord receipt;
    if (auto s=app.changes().previewChange(change,preview); !s.ok()) return s;
    if (auto s=app.changes().changeOrder(change,preview,receipt); !s.ok()) return s;
    return app.processWaitlist();
}

ServiceResult replay(ApplicationController &app,QDateTime &clock)
{
    Order changed,group,held;
    if (auto s=app.bookings().createBooking(trip("first",{"E1"},2),changed); !s.ok()) return s;
    clock=clock.addDays(1);
    if (auto s=move(app,changed,trip("upgrade",{"N1"},2,SeatClass::First)); !s.ok()) return s;
    if (auto s=app.bookings().createBooking(trip("group",{"X201","X202","X204"},4),group); !s.ok()) return s;
    if (auto s=app.bookings().createBooking(trip("full",{"E1"},3,SeatClass::Business),held); !s.ok()) return s;
    WaitOrder wait;
    auto queue=[&](QString key,int count){
        return app.waitlist().createWaitOrder(trip(key,{"E1"},count,SeatClass::Business),wait);
    };
    if (auto s=queue("expire",1); !s.ok()) return s;
    clock=clock.addSecs(3*3600);
    if (auto s=app.processWaitlist(); !s.ok()) return s;
    if (auto s=queue("cancel",2); !s.ok()) return s;
    if (auto s=app.waitlist().cancelWaitOrder(wait.waitID,wait.phoneNumber); !s.ok()) return s;
    clock=clock.addSecs(14*3600);
    if (auto s=move(app,changed,trip("return",{"E1"},2)); !s.ok()) return s;
    if (auto s=queue("fill",2); !s.ok()) return s;
    clock=clock.addSecs(25*60);
    RefundResult refund;
    if (auto s=app.refunds().refundOrder({held.orderID,held.phoneNumber,"analytics-open"},refund); !s.ok()) return s;
    if (auto s=app.processWaitlist(); !s.ok()) return s;
    clock=clock.addSecs(22*3600);
    if (auto s=app.bookings().createBooking(trip("connect",{"X201","X202"},2),group); !s.ok()) return s;
    if (auto s=queue("pending",3); !s.ok()) return s;
    return app.processWaitlist();
}
}

ApplicationController ApplicationController::statisticsDemo(bool animate)
{
    return ApplicationController(std::make_unique<QTemporaryDir>(),animate,true);
}

ServiceResult ApplicationController::seedStatistics()
{
    QDateTime clock=QDateTime::fromString("2026-12-17T16:00:00+08:00",Qt::ISODate);
    auto running=m_clock;
    m_clock=[&clock]{return clock;};
    auto result=replay(*this,clock);
    m_clock=running;
    return result;
}
}
