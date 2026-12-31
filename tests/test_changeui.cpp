// Qt 控件走真实选座、确认与落盘，截图仅导出到显式指定的测试临时目录。
#include "ChangeFixtures.h"
#include "ui/Theme.h"
#include "ui/dialogs/OrdersDialog.h"
#include "ui/dialogs/ChangeDialog.h"
#include "ui/dialogs/ChangeHistoryDialog.h"
#include "ui/dialogs/TransferSearchDialog.h"
#include <QCheckBox>
#include <QPushButton>
#include <QComboBox>
#include <QSpinBox>
#include <QLineEdit>
#include <QLabel>
#include <QApplication>
#include <QLockFile>
#include <QScrollArea>
using namespace changeFixture;
using namespace rail::ui;

namespace {
bool capture(QWidget &widget,const QString &name)
{
    QApplication::processEvents();
    auto path=qEnvironmentVariable("RAIL_CAPTURE_DIR");
    if (path.isEmpty()) return true;
    QTemporaryDir dir(QDir(path).filePath("change-XXXXXX"));
    if (!dir.isValid()) return false;
    dir.setAutoRemove(false);
    return widget.grab().save(dir.filePath(name+".png"));
}
}
class ChangeUiTest : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() { theme::install(*qApp); }
    void entry()
    {
        QTemporaryDir dir;
        installNetwork(dir);
        auto now=clockNow();
        ApplicationController app(dir.path(),[&]{return now;});
        app.initialize();
        auto o=buy(app,path(1,"original"));
        OrdersDialog orders(app);
        orders.show();
        auto *start=orders.findChild<QPushButton *>("requestChange");
        QVERIFY(start->isEnabled());
        QVERIFY(!orders.findChild<QPushButton *>("changeHistory")->isEnabled());
        now=at(180);
        orders.selectOrder(o.orderID);
        QVERIFY(!start->isEnabled());
        QVERIFY(orders.findChild<QLabel *>("changeReason")->text().contains("已开始"));
    }
    void route()
    {
        auto app=ApplicationController::courseDemo(false);
        auto o=app.bookings().findBooking("COURSE-03");
        QVERIFY(o);
        const auto view=app.bookings().describe(o->legs.first());
        TrainSearchQuery q{view.from.stationName,view.to.stationName,view.from.departureTime.date(),
                           o->legs.first().seatClass,o->ticketCount};
        TransferSearchDialog search(app,nullptr,q);
        search.selectForChange(app,o->orderID);
        search.show();
        QTRY_VERIFY(search.findChild<QPushButton *>("routeCard1"));
        QVERIFY(!search.findChild<QComboBox *>("startStation")->isEnabled());
        QVERIFY(!search.findChild<QSpinBox *>("passengerCount")->isEnabled());
        QVERIFY(search.findChild<QCheckBox *>("includeWaitlist")->isHidden());
        QVERIFY(capture(search,"ChangeRoutes"));
        search.findChild<QPushButton *>("bookJourney")->click();
        QVERIFY(search.choice());
        QCOMPARE(search.choice()->status,RouteStatus::AVAILABLE);
        search.findChild<QCheckBox *>("changeEndpoints")->click();
        QVERIFY(search.findChild<QComboBox *>("startStation")->isEnabled());
        QVERIFY(!search.findChild<QSpinBox *>("passengerCount")->isEnabled());
    }
    void changeJourney_data()
    {
        QTest::addColumn<int>("width");
        QTest::addColumn<int>("height");
        QTest::newRow("compact")<<960<<580;
        QTest::newRow("normal")<<1200<<760;
        QTest::newRow("wide")<<1440<<900;
    }
    void changeJourney()
    {
        QFETCH(int,width);
        QFETCH(int,height);
        auto app=ApplicationController::courseDemo(false);
        auto order=app.bookings().findBooking("COURSE-03");
        QVERIFY(order);
        auto view=app.bookings().describe(order->legs.first());
        auto q=query(view.from.stationName,view.to.stationName);
        q.passengerCount=order->ticketCount;
        TransferSearchResults routes;
        QVERIFY(app.searchTransfers(q,routes).ok());
        std::optional<TransferRoute> transfer;
        for (const auto &r:routes.routes)
            if (r.itinerary.legs.size()==2 && r.groupFare!=order->totalAmount) { transfer=r; break; }
        QVERIFY(transfer);
        ChangeDialog dialog(app,*order,*transfer);
        dialog.resize(width,height);
        dialog.show();
        const auto suffix=QString::number(width);
        auto button=[&](const char *s){return dialog.findChild<QPushButton *>(s);};
        button("legState1")->click();
        button("demoChangePhone")->click();
        QVERIFY(capture(dialog,"ChangeSeats"+suffix));
        QCOMPARE(dialog.size(),QSize(width,height));
        button("changeNext")->click();
        auto *consent=dialog.findChild<QCheckBox *>("changeConsent");
        QVERIFY2(consent->isVisible(),qPrintable(dialog.findChild<QLabel *>("changeMessage")->text()));
        QVERIFY(!button("changeNext")->isEnabled());
        QVERIFY(dialog.findChild<QWidget *>("oldJourney"));
        QVERIFY(dialog.findChild<QWidget *>("newJourney"));
        auto *price=dialog.findChild<QLabel *>("changeDifference");
        QVERIFY(price->text().contains(transfer->groupFare>order->totalAmount?"模拟补款":"模拟退款"));
        consent->click();
        QVERIFY(capture(dialog,"ChangeCompare"+suffix));
        button("changeNext")->click();
        QVERIFY2(dialog.findChild<QScrollArea *>("changeReceipt"),qPrintable(dialog.findChild<QLabel *>("changeMessage")->text()));
        QVERIFY(capture(dialog,"ChangeReceipt"+suffix));
        auto changed=app.bookings().findBooking(order->orderID);
        QCOMPARE(changed->legs.size(),2);
        QCOMPARE(changed->totalAmount,transfer->groupFare);
        ChangeHistoryDialog history(*changed);
        history.show();
        QCOMPARE(history.findChild<QComboBox *>("changeRecords")->count(),1);
        QVERIFY(capture(history,"ChangeHistory"));
    }
    void locked()
    {
        QTemporaryDir dir;
        installNetwork(dir);
        ApplicationController app(dir.path(),clockNow);
        app.initialize();
        auto o=buy(app,path(1,"original",1));
        TransferSearchResults routes;
        QVERIFY(app.searchTransfers(query(),routes).ok());
        QVERIFY(!routes.routes.isEmpty());
        ChangeDialog d(app,o,routes.routes.first());
        d.show();
        d.findChild<QLineEdit *>("changePhone")->setText(o.phoneNumber);
        auto *button=d.findChild<QPushButton *>("changeNext");
        button->click();
        d.findChild<QCheckBox *>("changeConsent")->click();
        QLockFile lock(StateDataStore(dir.path()).lockPath());
        QVERIFY(lock.tryLock());
        button->click();
        QVERIFY(d.findChild<QLabel *>("changeMessage")->text().contains("另一实例"));
        QVERIFY(app.changes().getChangeHistory(o.orderID).isEmpty());
    }
};
QTEST_MAIN(ChangeUiTest)
#include "test_changeui.moc"
