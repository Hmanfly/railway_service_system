// 真实 Qt 控件驱动候选分配与整单提交，每次测试均创建独立演示会话。
#include "JourneyFixtures.h"
#include "ui/widgets/JourneySeatPicker.h"
#include "ui/Theme.h"
#include "ui/dialogs/BookingDialog.h"
#include "ui/dialogs/TransferSearchDialog.h"
#include "ui/dialogs/WaitRequestDialog.h"
#include "ui/dialogs/WaitlistDialog.h"
#include "ui/dialogs/OrdersDialog.h"
#include <QCheckBox>
#include <QTimer>
#include <QTableWidget>
#include <QScopeGuard>
#include <QTest>
#include <QLineEdit>
#include <QApplication>
#include <QPushButton>
#include <QComboBox>
#include <QLabel>
#include <QScrollArea>
using namespace journeyFixture;
using namespace rail::ui;
namespace {
bool capture(QWidget &widget, const QString &name)
{
    QApplication::processEvents();
    const auto path = qEnvironmentVariable("RAIL_CAPTURE_DIR");
    if (path.isEmpty()) return true;
    QTemporaryDir dir(QDir(path).filePath("journey-XXXXXX"));
    if (!dir.isValid()) return false;
    dir.setAutoRemove(false);
    return widget.grab().save(dir.filePath(name + ".png"));
}
}
class JourneyUiTest : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() { theme::install(*qApp); }
    void accessibleSelection()
    {
        auto app=ApplicationController::courseDemo(false);
        TransferSearchDialog search(app);
        search.show();
        search.findChild<QPushButton *>("sampleRoute3")->click();
        QTRY_VERIFY(search.findChild<QPushButton *>("routeCard1"));
        // 模拟直接改变复选状态，不发送鼠标点击。
        auto *buy=search.findChild<QPushButton *>("bookJourney");
        QVERIFY(!buy->isEnabled());
        search.findChild<QPushButton *>("routeCard1")->setChecked(true);
        QVERIFY(search.findChild<QLabel *>("routeTitle")->text().contains("02"));
        QVERIFY(search.findChild<QLabel *>("routeFare")->text().contains("124.00"));
        QVERIFY(buy->isEnabled());
        search.findChild<QPushButton *>("routeCard0")->setChecked(true);
        QVERIFY(!buy->isEnabled());
        QVERIFY(search.findChild<QLabel *>("routeFare")->text().contains("112.00"));
    }
    void comparison()
    {
        auto app=ApplicationController::courseDemo(false);
        TransferSearchDialog search(app);
        search.show();
        auto button=[&](const char *name){return search.findChild<QPushButton *>(name);};
        button("sampleRoute3")->click();
        QTRY_VERIFY(button("routeCard1"));
        auto *mode=search.findChild<QCheckBox *>("includeWaitlist");
        QVERIFY(mode->isChecked());
        QVERIFY(!button("bookJourney")->isEnabled());
        for (auto size:{QSize(960,580),QSize(1440,900),QSize(1200,760)}) {
            search.resize(size);
            QVERIFY(capture(search,"JourneyRoutes"+QString::number(size.width())));
            QCOMPARE(search.size(),size);
        }
        QTimer::singleShot(0,&search,[&] {
            auto *dialog=search.findChild<QDialog *>("journeyComparison");
            QVERIFY(dialog);
            auto close=qScopeGuard([dialog]{dialog->reject();});
            auto *table=dialog->findChild<QTableWidget *>();
            QCOMPARE(table->rowCount(),2);
            QVERIFY(table->item(0,6)->text().contains("需候补"));
            table->selectRow(1);
            QVERIFY(capture(*dialog,"JourneyComparison"));
            close.dismiss();
            dialog->accept();
        });
        button("compareRoutes")->click();
        QVERIFY(button("routeCard1")->isChecked());
        QVERIFY(button("bookJourney")->isEnabled());
        mode->click();
        QTRY_VERIFY(button("routeCard0"));
        QVERIFY(!button("routeCard1"));
        QVERIFY(button("routeCard0")->accessibleName().contains("C202"));
    }
    void demoPurchase()
    {
        auto app=ApplicationController::courseDemo(false);
        TransferSearchDialog search(app);
        search.show();
        const auto count=app.orderCount();
        search.findChild<QPushButton *>("sampleRoute4")->click();
        QTRY_VERIFY(search.findChild<QPushButton *>("routeCard1"));
        search.findChild<QPushButton *>("routeCard1")->click();
        QTimer::singleShot(0,&search,[&] {
            auto *dialog=search.findChild<BookingDialog *>();
            QVERIFY(dialog);
            auto close=qScopeGuard([dialog]{dialog->reject();});
            auto *next=dialog->findChild<QPushButton *>("bookingNext");
            next->click();
            dialog->findChild<QPushButton *>("journeySample")->click();
            next->click();
            auto *legs=dialog->findChild<QComboBox *>("journeyLeg");
            QCOMPARE(legs->count(),4);
            dialog->findChild<QPushButton *>("legState1")->setChecked(true);
            QCOMPARE(legs->currentIndex(),1);
            auto *map=dialog->findChild<QScrollArea *>("seatPlane");
            auto seats=map->widget()->findChildren<QPushButton *>();
            QVERIFY(seats.size()>=5);
            const auto id1=seats.at(2)->objectName(), id2=seats.at(4)->objectName();
            seats.at(2)->click();
            map->widget()->findChild<QPushButton *>(id2)->click();
            dialog->resize(960,580);
            QVERIFY(capture(*dialog,"JourneyCompact"));
            QCOMPARE(dialog->size(),QSize(960,580));
            dialog->resize(1120,735);
            QVERIFY(capture(*dialog,"JourneySeats"));
            next->click();
            QVERIFY(capture(*dialog,"JourneyConfirm"));
            QVERIFY(dialog->findChild<QLabel *>("orderReceipt")->text().contains("待最终确认"));
            next->click();
            QCOMPARE(app.orderCount(),count+1);
            const auto o=app.bookings().findBookingsByPhone(app.demoPassengers(0).second).first();
            QCOMPARE(o.legs.size(),4);
            QCOMPARE(o.totalAmount,17600);
            QCOMPARE(o.legs.at(1).seatIDs,QStringList({id1.mid(5),id2.mid(5)}));
            QVERIFY(capture(*dialog,"JourneyTicket"));
            close.dismiss();
            next->click();
        });
        search.findChild<QPushButton *>("bookJourney")->click();
        QCOMPARE(app.orderCount(),count+1);
    }
    void demoWait()
    {
        auto app=ApplicationController::courseDemo(false);
        TransferSearchDialog search(app);
        search.show();
        search.findChild<QPushButton *>("sampleRoute3")->click();
        QTRY_VERIFY(search.findChild<QPushButton *>("routeCard1"));
        const auto old=inventoryFixture::matrix(app.trainManager());
        QTimer::singleShot(0,&search,[&] {
            auto *dialog=search.findChild<WaitRequestDialog *>();
            QVERIFY(dialog);
            auto close=qScopeGuard([dialog]{dialog->reject();});
            QCOMPARE(dialog->findChild<QTableWidget *>("waitLegs")->rowCount(),3);
            dialog->findChild<QPushButton *>("sample2")->click();
            auto *submit=dialog->findChild<QPushButton *>("submitWait");
            submit->click();
            QCOMPARE(submit->text(),"确认加入候补");
            QVERIFY(capture(*dialog,"JourneyWait"));
            QTimer::singleShot(0,&search,[&] {
                auto *queue=search.findChild<WaitlistDialog *>();
                QVERIFY(queue);
                auto back=qScopeGuard([queue]{queue->reject();});
                for (int i=0;i<3;++i) {
                    auto *state=queue->findChild<QLabel *>(QString("waitProgress%1").arg(i));
                    QVERIFY(state && state->text().contains(i==1?"余票不足":"库存充足"));
                }
                queue->resize(1200,760);
                QVERIFY(capture(*queue,"JourneyPending"));
            });
            close.dismiss();
            submit->click();
        });
        search.findChild<QPushButton *>("waitJourney")->click();
        QCOMPARE(old,inventoryFixture::matrix(app.trainManager()));
        QCOMPARE(app.waitlist().getWaitingList().size(),1);
        const auto id=app.waitlist().getWaitingList().first().waitID;
        waitFixture::release(app,app.bookings().findBooking("COURSE-08").value());
        QVERIFY(app.processWaitlist().ok());
        const auto order=app.waitlist().findWaitOrder(id)->fulfilledOrderID;
        QVERIFY(!order.isEmpty());
        WaitlistDialog fulfilled(app,nullptr,id);
        fulfilled.resize(1200,810);
        fulfilled.show();
        QCOMPARE(fulfilled.findChildren<QLabel *>("assignedSeats").size(),3);
        QVERIFY(capture(fulfilled,"JourneyFulfilled"));
        OrdersDialog history(app);
        history.selectOrder(order);
        history.resize(1200,760);
        history.show();
        QVERIFY(history.findChild<QLabel *>("orderSource")->text().contains("候补兑现"));
        QVERIFY(capture(history,"JourneyOrder"));
    }
    void purchase_data()
    {
        QTest::addColumn<bool>("conflict");
        QTest::newRow("issued") << false;
        QTest::newRow("stale") << true;
    }
    void purchase()
    {
        QFETCH(bool,conflict);
        QTemporaryDir dir;
        installChain(dir,4);
        ApplicationController app(dir.path(),clockNow);
        app.initialize();
        auto r=trip(app,4);
        BookingDialog d(app,*r.selection);
        d.resize(960,580);
        d.show();
        auto *next=d.findChild<QPushButton *>("bookingNext");
        next->click();
        next->click();
        QVERIFY(d.findChild<QLabel *>("bookingError")->isVisible());
        d.findChild<QLineEdit *>("contactPhone")->setText(r.phoneNumber);
        for (int i=0;i<2;++i) d.findChild<QLineEdit *>(QString("passenger%1").arg(i+1))->setText(r.passengerNames[i]);
        next->click();
        QCOMPARE(d.findChild<QComboBox *>("journeyLeg")->count(),4);
        next->click();
        QVERIFY(d.findChild<QLabel *>("orderReceipt")->text().contains("待最终确认"));
        QCOMPARE(app.revision(),0);
        if (conflict) waitFixture::buy(app,segment(2,"other"));
        next->click();
        QCOMPARE(app.revision(),1);
        if (conflict) {
            QVERIFY(d.findChild<QLabel *>("bookingError")->text().contains("未出票"));
            QVERIFY(d.findChild<JourneySeatPicker *>()->isVisible());
            return;
        }
        const auto order=app.bookings().getBookingHistory().first();
        QCOMPARE(order.legs.size(),4);
        QVERIFY(d.findChild<QLabel *>("orderReceipt")->text().contains(order.orderID));
        auto *last=d.findChild<QLabel *>("ticketSeats3");
        QVERIFY(last->text().contains(order.legs.last().seatIDs.last()));
        d.findChild<QPushButton *>("ticketLeg3")->click();
        QVERIFY(last->isHidden());
        next->click();
        QCOMPARE(d.result(),int(QDialog::Accepted));
    }
    void picker()
    {
        QTemporaryDir dir;
        installChain(dir,3);
        ApplicationController app(dir.path(),clockNow);
        app.initialize();
        auto r=trip(app,3);
        JourneySeatPicker picker(app,r);
        picker.refresh();
        picker.resize(960,430);
        picker.show();
        auto *map=picker.findChild<QScrollArea *>("seatPlane");
        auto click=[&](QString id) { map->widget()->findChild<QPushButton *>("seat_"+id)->click(); };
        picker.findChild<QComboBox *>("showCarriage")->setCurrentIndex(0);
        click("solo");
        QVERIFY(!picker.apply(r).ok());
        click("pair-left");
        QVERIFY(picker.apply(r).ok());
        QCOMPARE(r.legs.first().selectedSeatIDs,QStringList({"solo","pair-left"}));
        picker.findChild<QComboBox *>("journeyLeg")->setCurrentIndex(1);
        picker.findChild<QComboBox *>("journeyPosition")->setCurrentIndex(1);
        picker.findChild<QPushButton *>("allPreferences")->click();
        QVERIFY(!picker.apply(r).ok());
        picker.findChild<QComboBox *>("journeyLeg")->setCurrentIndex(0);
        picker.findChild<QPushButton *>("autoSeats")->click();
        QVERIFY(picker.apply(r).ok());
        for (const auto &leg:r.legs) QCOMPARE(leg.preference.seatPosition.value(),SeatPosition::Window);
        QVERIFY(capture(picker,"Selector"));
        QCOMPARE(app.revision(),0);
    }
};
QTEST_MAIN(JourneyUiTest)
#include "test_transferbookingui.moc"
