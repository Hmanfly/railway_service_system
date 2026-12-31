// 在隔离目录驱动实际桌面入口，核对查询范围、登录边界和业务联动。
#include "infrastructure/AdminAccount.h"
#include "infrastructure/ApplicationController.h"
#include "ui/PassengerWindow.h"
#include "ui/MainWindow.h"
#include "ui/Theme.h"
#include "ui/dialogs/OrdersDialog.h"
#include "ui/dialogs/WaitlistDialog.h"
#include "ui/dialogs/BookingDialog.h"
#include "ui/dialogs/RefundDialog.h"
#include "ui/dialogs/WaitRequestDialog.h"
#include <QApplication>
#include <QComboBox>
#include <QCheckBox>
#include <QDateEdit>
#include <QPropertyAnimation>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QScopeGuard>
#include <QSpinBox>
#include <QTableWidget>
#include <QtTest>

using namespace rail;
using namespace rail::ui;
namespace {
QDateTime clockNow() { return QDateTime::fromString("2032-02-28T10:00:00+08:00",Qt::ISODate); }
struct Fixture {
    QTemporaryDir dir;
    ApplicationController app{dir.filePath("plans"),clockNow};
    QString account = dir.filePath("admin.json");
    Fixture() { app.initializePractice(); }
    PassengerWindow window() { return PassengerWindow(app,account,app.dataDirectory(),dir.filePath("local")); }
    BookingRequest trip(const QString &name,const QString &phone) {
        BookingRequest request;
        request.passengerCount=1;
        request.phoneNumber=phone;
        request.passengerNames={name};
        request.idempotencyKey=QUuid::createUuid().toString(QUuid::Id128);
        request.legs.append({app.admin().list().first().runID,0,4,clockNow().date(),{}});
        return request;
    }
};
QPushButton *button(QWidget &w,QString id) { return w.findChild<QPushButton *>(id); }
QLineEdit *edit(QWidget &w,QString id) { return w.findChild<QLineEdit *>(id); }
void frame(QWidget &w,QString name) {
    QApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
    QApplication::processEvents();
    const auto dir=qEnvironmentVariable("RAIL_CAPTURE_DIR");
    if (!dir.isEmpty()) {
        QTest::qWait(300);
        QVERIFY(w.grab().save(QDir(dir).filePath(name+".png")));
    }
}
}
class PassengerTest : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() { theme::install(*qApp); }
    void homeNavigation() {
        Fixture f;
        auto w=f.window();
        w.show();
        QTRY_VERIFY(w.isVisible());
        auto *home=button(w,"homeEntry");
        auto *tickets=button(w,"tickets");
        auto *banner=w.findChild<QWidget *>("banner");
        auto *count=w.findChild<QSpinBox *>("travellers");
        auto *date=w.findChild<QDateEdit *>("travelDate");
        auto *type=w.findChild<QComboBox *>("travelClass");
        auto *from=w.findChild<QComboBox *>("origin");
        auto *to=w.findChild<QComboBox *>("destination");
        QVERIFY(home && tickets && banner && count && date && type && from && to);
        QVERIFY(home->property("active").toBool());
        const QString start=from->currentText(), end=to->currentText();
        count->setValue(2);
        type->setCurrentIndex(1);
        const auto next=date->date().addDays(1);
        date->setDate(next);
        tickets->click();
        QVERIFY(tickets->property("active").toBool());
        QVERIFY(!banner->isVisible());
        QVERIFY(w.findChild<QTableWidget *>("directResults")->rowCount()>0);
        button(w,"transferMode")->click();
        // 搜索尚未完成即返回，旧的异步结果不能覆盖首页。
        home->click();
        QTRY_VERIFY(!w.findChild<QDialog *>("transferSearchDialog"));
        QVERIFY(banner->isVisible());
        QCOMPARE(count->value(),2);
        QCOMPARE(type->currentIndex(),1);
        QCOMPARE(date->date(),next);
        QCOMPARE(from->currentText(),start);
        QCOMPARE(to->currentText(),end);
        QVERIFY(button(w,"transferMode")->isChecked());
        button(w,"myOrders")->click();
        edit(w,"lookupPhone")->setText("13000000001");
        edit(w,"lookupProof")->setText("乘客");
        home->click();
        QVERIFY(edit(w,"lookupPhone")->text().isEmpty());
        QVERIFY(edit(w,"lookupProof")->text().isEmpty());
        QVERIFY(home->property("active").toBool());
        QVERIFY(!button(w,"myOrders")->property("active").toBool());
        QVERIFY(!w.findChild<MainWindow *>());
    }
    void motionPreferences() {
        Fixture f;
        auto w=f.window();
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        auto *banner=w.findChild<QWidget *>("banner");
        auto *marker=w.findChild<QWidget *>("navIndicator");
        auto *swap=button(w,"swapStations");
        auto *spin=swap->findChild<QVariantAnimation *>("swapMotion");
        auto *glide=w.findChild<QPropertyAnimation *>("navGlide");
        QVERIFY(banner && marker && spin && glide);
        const auto first=banner->grab().toImage();
        QTRY_VERIFY(first!=banner->grab().toImage());
        swap->click();
        QCOMPARE(spin->state(),QAbstractAnimation::Running);
        auto *orders=button(w,"myOrders");
        orders->click();
        QCOMPARE(glide->state(),QAbstractAnimation::Running);
        QTRY_COMPARE(glide->state(),QAbstractAnimation::Stopped);
        QCOMPARE(marker->geometry().center().y(),orders->geometry().center().y());
        const auto frozen=banner->grab().toImage();
        QTest::qWait(100);
        QVERIFY(frozen==banner->grab().toImage());
        auto settings=f.app.settings();
        settings.animationEnabled=false;
        QVERIFY(f.app.saveSettings(settings).ok());
        button(w,"homeEntry")->click();
        QVERIFY(!banner->graphicsEffect());
        QCOMPARE(glide->state(),QAbstractAnimation::Stopped);
        const auto still=banner->grab().toImage();
        swap->click();
        QCOMPARE(spin->state(),QAbstractAnimation::Stopped);
        QTest::qWait(120);
        QVERIFY(still==banner->grab().toImage());
        settings.animationEnabled=true;
        QVERIFY(f.app.saveSettings(settings).ok());
        const auto resumed=banner->grab().toImage();
        QTRY_VERIFY(resumed!=banner->grab().toImage());
    }
    void account() {
        QTemporaryDir dir;
        const QString path=dir.filePath("auth/account.json");
        AdminAccount account(path);
        QVERIFY(!account.exists());
        QVERIFY(!account.create("","long-enough").ok());
        QVERIFY(!account.create("admin","short").ok());
        QVERIFY(account.create("local","private-test").ok());
        QVERIFY(!account.create("second","private-test").ok());
        QVERIFY(!account.verify("other","private-test").ok());
        QVERIFY(!account.verify("local","wrong-pass").ok());
        QVERIFY(AdminAccount(path).verify("local","private-test").ok());
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadWrite));
        QVERIFY(!file.readAll().contains("private-test"));
        QVERIFY(file.resize(0));
        file.close();
        QVERIFY(!account.verify("local","private-test").ok());
        QVERIFY(!account.create("local","private-test").ok());
    }
    void customerHome() {
        Fixture f;
        auto w=f.window();
        w.show();
        frame(w,"home");
        w.resize(1440,900);
        frame(w,"large");
        for (auto id:{"tickets","myOrders","operations","directMode","transferMode","searchTickets"})
            QVERIFY(button(w,id)->isVisible());
        QVERIFY(!w.findChild<MainWindow *>());
        for (auto id:{"chartEntry","ordersEntry","demoEntry","analyticsDemo","workspaceMenu"})
            QVERIFY(!button(w,id));
        w.resize(960,580);
        frame(w,"small");
        QCOMPARE(w.size(),QSize(960,580));
        auto *from=w.findChild<QComboBox *>("origin");
        auto *to=w.findChild<QComboBox *>("destination");
        const QString start=from->currentText();
        button(w,"swapStations")->click();
        QCOMPARE(to->currentText(),start);
        button(w,"swapStations")->click();
        button(w,"searchTickets")->click();
        frame(w,"direct");
        auto *rows=w.findChild<QTableWidget *>("directResults");
        QCOMPARE(rows->rowCount(),3);
        QVERIFY(button(w,"bookSelected")->isVisible());
        for (auto id:{"showOrders","showLogs","showWaitlist","showInventory"})
            QVERIFY(!button(w,id)->isVisible());
        button(w,"transferMode")->click();
        QCOMPARE(from->currentText(),start);
        w.resize(1200,760);
        button(w,"searchTickets")->click();
        QTRY_VERIFY_WITH_TIMEOUT(button(w,"routeCard0"),5000);
        QVERIFY(button(w,"routeCard0")->accessibleName().contains("换乘"));
        for (auto id:{"journeyOrders","journeyQueue"})
            QVERIFY(!button(w,id)->isVisible());
        frame(w,"transfer");
        w.resize(960,580);
        frame(w,"transferSmall");
        QVERIFY(button(w,"openTimeline")->isVisible());
        QVERIFY(w.rect().contains(button(w,"bookJourney")->mapTo(&w,QPoint(1,1))));
        QTimer::singleShot(0,&w,[&] {
            auto *d=qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(d);
            d->reject();
            QVERIFY(d->findChild<QWidget *>("routeTimeline"));
        });
        button(w,"openTimeline")->click();
        button(w,"myOrders")->click();
        frame(w,"lookup");
        button(w,"lookupOrders")->click();
        QVERIFY(!w.findChild<OrdersDialog *>());
        edit(w,"lookupPhone")->setText("13000000001");
        button(w,"tickets")->click();
        QVERIFY(edit(w,"lookupPhone")->text().isEmpty());
    }
    void adminSession() {
        Fixture f;
        auto w=f.window();
        w.show();
        QTimer::singleShot(0,&w,[&]{
            auto *login=w.findChild<QDialog *>("adminLogin");
            QVERIFY(login);
            auto close=qScopeGuard([login]{ login->reject(); });
            QVERIFY(!w.findChild<MainWindow *>());
            edit(*login,"adminUser")->setText("owner");
            edit(*login,"adminPassword")->setText("different");
            edit(*login,"confirmPassword")->setText("test-only");
            button(*login,"adminSubmit")->click();
            QVERIFY(!QFile::exists(f.account));
            edit(*login,"adminPassword")->setText("test-only");
            QTimer::singleShot(0,&w,[&]{
                auto *host=w.findChild<QDialog *>("operationsSession");
                QVERIFY(host);
                auto close=qScopeGuard([host]{ host->reject(); });
                auto *admin=host->findChild<MainWindow *>();
                QVERIFY(admin);
                frame(*host,"operations");
                QVERIFY(!button(*admin,"demoEntry")->isVisible());
                for (auto *a:button(*admin,"workspaceMenu")->menu()->actions())
                    QVERIFY(!a->text().contains("演示"));
                button(*admin,"ordersEntry")->click();
                QVERIFY(button(*admin,"allOrders")->isVisible());
                QVERIFY(button(*admin,"logout")->isVisible());
                button(*admin,"logout")->click();
            });
            close.dismiss();
            button(*login,"adminSubmit")->click();
        });
        button(w,"operations")->click();
        QVERIFY(QFile::exists(f.account));
        QVERIFY(!w.findChild<MainWindow *>());
        QTimer::singleShot(0,&w,[&]{
            auto *login=w.findChild<QDialog *>("adminLogin");
            QVERIFY(login);
            auto close=qScopeGuard([login]{ login->reject(); });
            frame(*login,"login");
            QVERIFY(!edit(*login,"confirmPassword"));
            edit(*login,"adminUser")->setText("owner");
            edit(*login,"adminPassword")->setText("wrong");
            button(*login,"adminSubmit")->click();
            QVERIFY(login->isVisible());
            QVERIFY(!w.findChild<MainWindow *>());
        });
        button(w,"operations")->click();
        QVERIFY(!w.findChild<MainWindow *>());
        QTimer::singleShot(0,&w,[&]{
            auto *login=w.findChild<QDialog *>("adminLogin");
            QVERIFY(login);
            edit(*login,"adminUser")->setText("owner");
            edit(*login,"adminPassword")->setText("test-only");
            QTimer::singleShot(0,&w,[&] {
                auto *host=w.findChild<QDialog *>("operationsSession");
                QVERIFY(host);
                host->reject();
            });
            button(*login,"adminSubmit")->click();
            if (login->isVisible()) login->reject();
        });
        button(w,"operations")->click();
        QVERIFY(!w.findChild<MainWindow *>());
    }
    void ticketToRefundToWait() {
        Fixture f;
        auto w=f.window();
        w.show();
        w.findChild<QComboBox *>("travelClass")->setCurrentIndex(2);
        w.findChild<QSpinBox *>("travellers")->setValue(3);
        button(w,"searchTickets")->click();
        auto *rows=w.findChild<QTableWidget *>("directResults");
        QCOMPARE(rows->rowCount(),3);
        QTimer::singleShot(0,&w,[&] {
            auto *d=w.findChild<BookingDialog *>();
            QVERIFY(d);
            auto close=qScopeGuard([d]{d->reject();});
            auto *next=button(*d,"bookingNext");
            next->click();
            edit(*d,"contactPhone")->setText("13000000001");
            for (int i=1;i<=3;++i) edit(*d,QString("passenger%1").arg(i))->setText(QString("乘客%1").arg(i));
            next->click();
            next->click();
            next->click();
            QVERIFY(d->findChild<QLabel *>("orderReceipt")->text().contains("已出票"));
        });
        button(w,"bookSelected")->click();
        QCOMPARE(rows->rowCount(),2);
        w.findChild<QCheckBox *>("fullTimetable")->setChecked(true);
        QCOMPARE(rows->rowCount(),3);
        rows->selectRow(0);
        QVERIFY(button(w,"joinWaitlist")->isEnabled());
        QTimer::singleShot(0,&w,[&] {
            auto *d=w.findChild<WaitRequestDialog *>();
            QVERIFY(d);
            auto close=qScopeGuard([d]{d->reject();});
            edit(*d,"waitPhone")->setText("13000000002");
            edit(*d,"waitNames")->setText("候补甲、候补乙、候补丙");
            auto *next=button(*d,"submitWait");
            next->click();
            QCOMPARE(next->text(),"确认加入候补");
            QTimer::singleShot(0,&w,[&]{
                auto *active=qobject_cast<QDialog *>(QApplication::activeModalWidget());
                QVERIFY(active);
                active->reject();
                QVERIFY(qobject_cast<QMessageBox *>(active));
                QVERIFY(!w.findChild<WaitlistDialog *>());
            });
            close.dismiss();
            next->click();
        });
        button(w,"joinWaitlist")->click();
        QCOMPARE(f.app.waitlist().getWaitingList().size(),1);
        const auto first=f.app.bookings().getBookingHistory().first();
        const auto wait=f.app.waitlist().getWaitingList().first();
        WaitlistDialog wrong(f.app,nullptr,{},PassengerLookup{first.phoneNumber,wait.waitID});
        QCOMPARE(wrong.findChild<QTableWidget *>("waitRows")->rowCount(),0);
        button(w,"myOrders")->click();
        edit(w,"lookupPhone")->setText(first.phoneNumber);
        edit(w,"lookupProof")->setText(first.orderID);
        QTimer::singleShot(0,&w,[&]{
            auto *d=w.findChild<OrdersDialog *>();
            QVERIFY(d);
            auto close=qScopeGuard([d]{d->reject();});
            QTimer::singleShot(0,d,[&]{
                auto *r=w.findChild<RefundDialog *>();
                QVERIFY(r);
                auto close=qScopeGuard([r]{r->reject();});
                edit(*r,"refundPhone")->setText(first.phoneNumber);
                button(*r,"refundNext")->click();
                QVERIFY(!r->findChild<QTableWidget *>("refundMatrix")->isVisible());
                r->findChild<QCheckBox *>("refundConsent")->click();
                button(*r,"refundNext")->click();
                QVERIFY(r->findChild<QLabel *>("refundReceipt"));
            });
            button(*d,"requestRefund")->click();
        });
        button(w,"lookupOrders")->click();
        QTRY_COMPARE_WITH_TIMEOUT(f.app.orderCount(),2u,9000);
        edit(w,"lookupPhone")->setText(wait.phoneNumber);
        edit(w,"lookupProof")->setText(wait.waitID);
        QTimer::singleShot(0,&w,[&]{
            auto *d=w.findChild<WaitlistDialog *>();
            QVERIFY(d);
            auto close=qScopeGuard([d]{d->reject();});
            QVERIFY(!button(*d,"waitLogs")->isVisible());
            QCOMPARE(d->findChild<QTableWidget *>("waitRows")->rowCount(),1);
            QVERIFY(d->findChild<QLabel *>("waitReceipt"));
            frame(*d,"wait");
            QTimer::singleShot(0,d,[&]{
                auto *orders=w.findChild<OrdersDialog *>();
                QVERIFY(orders);
                auto close=qScopeGuard([orders]{orders->reject();});
                QCOMPARE(orders->findChild<QTableWidget *>("orderResults")->rowCount(),1);
                QVERIFY(!button(*orders,"allOrders")->isVisible());
                QVERIFY(!orders->findChild<QLabel *>("detailOrderID")->text().contains(first.orderID));
            });
            button(*d,"viewFulfilled")->click();
        });
        button(w,"lookupWait")->click();
    }
    void privateOrders() {
        Fixture f;
        Order a,b,c;
        QVERIFY(f.app.bookings().createBooking(f.trip("小北","13000000001"),a).ok());
        QVERIFY(f.app.bookings().createBooking(f.trip("小南","13000000001"),b).ok());
        QVERIFY(f.app.bookings().createBooking(f.trip("小北","13000000002"),c).ok());
        auto w=f.window();
        w.show();
        button(w,"myOrders")->click();
        edit(w,"lookupPhone")->setText(a.phoneNumber);
        edit(w,"lookupProof")->setText("小北");
        QTimer::singleShot(0,&w,[&]{
            auto *dialog=w.findChild<OrdersDialog *>();
            QVERIFY(dialog);
            auto close=qScopeGuard([dialog]{dialog->reject();});
            auto *rows=dialog->findChild<QTableWidget *>("orderResults");
            QCOMPARE(rows->rowCount(),1);
            QVERIFY(rows->item(0,0)->text().contains(a.orderID));
            QVERIFY(!button(*dialog,"allOrders")->isVisible());
            button(*dialog,"allOrders")->click();
            dialog->selectOrder(c.orderID);
            QCOMPARE(rows->rowCount(),1);
            QVERIFY(rows->item(0,0)->text().contains(a.orderID));
            QVERIFY(button(*dialog,"requestChange")->isEnabled());
            frame(*dialog,"personal");
        });
        button(w,"lookupOrders")->click();
        QVERIFY(edit(w,"lookupProof")->text().isEmpty());
        for (const auto &key : {PassengerLookup{},PassengerLookup{c.phoneNumber,b.orderID}}) {
            OrdersDialog scoped(f.app,nullptr,key);
            QCOMPARE(scoped.findChild<QTableWidget *>("orderResults")->rowCount(),0);
        }
        OrdersDialog all(f.app);
        QCOMPARE(all.findChild<QTableWidget *>("orderResults")->rowCount(),3);
    }
};
QTEST_MAIN(PassengerTest)
#include "test_passenger.moc"
