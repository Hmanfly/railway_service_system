// 用真实控件完成首用、跨页查询、选座、出票、重启和数据目录隔离。
#include "infrastructure/ApplicationController.h"
#include "ui/MainWindow.h"
#include "ui/Theme.h"
#include "ui/dialogs/BookingDialog.h"
#include "ui/dialogs/TransferSearchDialog.h"
#include "ui/pages/SeatBoard.h"
#include "ui/dialogs/WaitRequestDialog.h"
#include "ui/dialogs/WaitlistDialog.h"
#include "ui/dialogs/RefundDialog.h"
#include <QCheckBox>
#include <QApplication>
#include <QComboBox>
#include <QDateEdit>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QScopeGuard>
#include <QScrollArea>
#include <QSpinBox>
#include <QTableWidget>
#include <QtTest>

using namespace rail;
using namespace rail::ui;
namespace {
QDateTime clockNow() { return QDateTime::fromString("2032-02-28T10:00:00+08:00",Qt::ISODate); }
QPushButton *button(QWidget &root, QString id) { return root.findChild<QPushButton *>(id); }
void frame(QWidget &widget, const QString &name)
{
    QApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
    QApplication::processEvents();
    const auto dir = qEnvironmentVariable("RAIL_CAPTURE_DIR");
    if (!dir.isEmpty()) {
        QTest::qWait(320);
        QVERIFY(widget.grab().save(QDir(dir).filePath("Workspace-" + name + ".png")));
    }
}
}
class WorkspaceTest : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() { theme::install(*qApp); qApp->setApplicationVersion(RAIL_VERSION); }
    void freeNavigation() {
        QTemporaryDir dir;
        ApplicationController app(dir.path(),clockNow);
        app.initializePractice();
        MainWindow win(app);
        win.useWorkspace(dir.path(),dir.filePath("local"));
        win.show();
        for (int width : {1440,1200,960}) {
            win.resize(width, width == 1440 ? 900 : width == 960 ? 580 : 760);
            frame(win, "home" + QString::number(width));
            QCOMPARE(win.width(),width);
        }
        win.resize(1200,760);
        QVERIFY(!button(win,"demoEntry")->isVisible());
        QVERIFY(button(win,"workspaceMenu")->menu());
        button(win,"swapStations")->click();
        button(win,"quickDirect")->click();
        frame(win,"direct");
        QCOMPARE(win.findChild<QComboBox *>("startStation")->currentText(),"岚城南");
        QCOMPARE(win.findChild<QTableWidget *>("directResults")->rowCount(),3);
        button(win,"openTransfers")->click();
        QTRY_VERIFY(button(win,"routeCard0"));
        frame(win,"transfer");
        QVERIFY(!QApplication::activeModalWidget());
        for (const QString id : {"orders","wait","seat","train","chart","log","home"}) {
            auto *nav = button(win,id+"Entry");
            QVERIFY(nav && nav->isEnabled());
            nav->click();
            frame(win,id);
            QVERIFY(nav->property("active").toBool());
            QVERIFY(!QApplication::activeModalWidget());
            if (id != "home") {
                auto page = win.findChild<QDialog *>();
                QVERIFY(page && page->isVisible() && !page->isWindow());
            }
        }
        QVERIFY(button(win,"quickDirect")->isVisible());
        win.findChild<QComboBox *>("quickFrom")->setCurrentText("海岬");
        win.findChild<QComboBox *>("quickTo")->setCurrentText("雪原");
        button(win,"quickTransfer")->click();
        QTRY_VERIFY_WITH_TIMEOUT(button(win,"routeCard0"),5000);
        QVERIFY(button(win,"routeCard0")->accessibleName().contains("换乘 3 次"));
        frame(win,"multi");
    }
    void orderSurvivesRestart() {
        QTemporaryDir dir;
        ApplicationController app(dir.path(),clockNow);
        app.initializePractice();
        MainWindow win(app);
        win.useWorkspace(dir.path(),dir.filePath("local"));
        win.show();
        button(win,"seatEntry")->click();
        auto *board = win.findChild<SeatBoard *>();
        QVERIFY(board);
        auto *count = board->findChild<QSpinBox *>("boardCount");
        count->setValue(11);
        QVERIFY(!button(win,"boardBuy")->isEnabled());
        QVERIFY(button(win,"boardWait")->isEnabled());
        count->setValue(2);
        QVERIFY(button(win,"boardBuy")->isEnabled());
        QTimer::singleShot(0,&win,[&]{
            auto *dialog = win.findChild<BookingDialog *>();
            QVERIFY(dialog);
            const auto close = qScopeGuard([dialog]{dialog->reject();});
            auto *next = button(*dialog,"bookingNext");
            next->click();
            dialog->findChild<QLineEdit *>("contactPhone")->setText("13000000050");
            dialog->findChild<QLineEdit *>("passenger1")->setText("练习甲");
            dialog->findChild<QLineEdit *>("passenger2")->setText("练习乙");
            next->click();
            auto *plane = dialog->findChild<QScrollArea *>("seatPlane");
            QVERIFY(plane && plane->widget());
            auto choices = plane->widget()->findChildren<QPushButton *>();
            QVERIFY(choices.size()>=5);
            const auto second = choices.at(4)->objectName();
            choices.at(2)->click();
            button(*plane->widget(),second)->click();
            frame(*dialog,"selection");
            next->click();
            QVERIFY(dialog->findChild<QLabel *>("orderReceipt"));
            next->click();
            frame(*dialog,"issued");
            QVERIFY(dialog->findChild<QLabel *>("orderReceipt")->text().contains("已出票"));
        });
        button(win,"boardBuy")->click();
        QCOMPARE(app.orderCount(),1u);
        QVERIFY(win.findChild<QLabel *>("inventoryCount")->text().contains("8 / 10"));
        button(win,"ordersEntry")->click();
        frame(win,"history");
        QCOMPARE(win.findChild<QTableWidget *>("orderResults")->rowCount(),1);
        QVERIFY(button(win,"requestChange")->isEnabled());
        QVERIFY(button(win,"requestRefund")->isEnabled());
        button(win,"logEntry")->click();
        QVERIFY(win.findChild<QTableWidget *>("logRows")->rowCount()>=1);
        button(win,"homeEntry")->click();
        frame(win,"saved");
        ApplicationController restored(dir.path(),clockNow);
        restored.initializePractice();
        QCOMPARE(restored.orderCount(),1u);
        const auto order = restored.bookings().getBookingHistory().first();
        QCOMPARE(order.passengerNames.size(),2);
        QCOMPARE(order.legs.first().seatIDs.size(),2);
        SeatInventoryView view;
        QVERIFY(restored.inventory(order.legs.first().runID,0,4,SeatClass::Second,view).ok());
        QCOMPARE(view.availableSeatCount,8);
        QVERIFY(!QDir(dir.path()).exists("local"));
    }
    void waitRefundAndFulfill() {
        QTemporaryDir dir;
        ApplicationController app(dir.path(),clockNow);
        app.initializePractice();
        MainWindow win(app);
        win.useWorkspace(dir.path(), dir.filePath("local"));
        win.show();
        button(win,"quickDirect")->click();
        win.findChild<QComboBox *>("seatClass")->setCurrentIndex(2);
        win.findChild<QSpinBox *>("passengerCount")->setValue(3);
        button(win,"searchButton")->click();
        QVERIFY(button(win,"bookSelected")->isEnabled());
        QTimer::singleShot(0,&win,[&] {
            auto *dialog = win.findChild<BookingDialog *>();
            QVERIFY(dialog);
            const auto close = qScopeGuard([dialog]{dialog->reject();});
            auto *next = button(*dialog,"bookingNext");
            next->click();
            dialog->findChild<QLineEdit *>("contactPhone")->setText("10000000000");
            for (int i=1;i<=3;++i)
                dialog->findChild<QLineEdit *>(QString("passenger%1").arg(i))->setText(QString("乘客%1").arg(i));
            next->click();
            next->click();
            next->click();
            QVERIFY(dialog->findChild<QLabel *>("orderReceipt"));
        });
        button(win,"bookSelected")->click();
        QCOMPARE(app.orderCount(),1u);
        auto *rows = win.findChild<QTableWidget *>("directResults");
        QCOMPARE(rows->rowCount(),2);
        win.findChild<QCheckBox *>("fullTimetable")->click();
        QCOMPARE(rows->rowCount(),3);
        rows->selectRow(0);
        QVERIFY(!button(win,"bookSelected")->isEnabled());
        QTimer::singleShot(0,&win,[&] {
            auto *wait = win.findChild<WaitRequestDialog *>();
            QVERIFY(wait);
            auto close = qScopeGuard([wait]{wait->reject();});
            wait->findChild<QLineEdit *>("waitNames")->setText("旅客甲、旅客乙、旅客丙");
            wait->findChild<QLineEdit *>("waitPhone")->setText("10000000002");
            auto *send = button(*wait,"submitWait");
            send->click();
            QCOMPARE(send->text(),"确认加入候补");
            QTimer::singleShot(0,&win,[&]{
                auto *queue = win.findChild<WaitlistDialog *>();
                QVERIFY(queue);
                queue->reject();
            });
            close.dismiss();
            send->click();
        });
        button(win,"joinWaitlist")->click();
        QCOMPARE(app.waitlist().getWaitingList().size(),1);
        button(win,"ordersEntry")->click();
        QTimer::singleShot(0,&win,[&] {
            auto *refund = win.findChild<RefundDialog *>();
            QVERIFY(refund);
            const auto close = qScopeGuard([refund]{refund->reject();});
            refund->findChild<QLineEdit *>("refundPhone")->setText("10000000000");
            auto *next = button(*refund,"refundNext");
            next->click();
            refund->findChild<QCheckBox *>("refundConsent")->click();
            next->click();
            QVERIFY(refund->findChild<QLabel *>("refundReceipt"));
        });
        button(win,"requestRefund")->click();
        button(win,"waitEntry")->click();
        QTRY_COMPARE_WITH_TIMEOUT(app.orderCount(),2u,8500);
        QVERIFY(win.findChild<QLabel *>("waitReceipt"));
        QCOMPARE(app.waitlist().getWaitingList().size(),0);
        QCOMPARE(app.bookings().findBookingsByPhone("10000000002").size(),1);
        frame(win,"fulfilled");
    }

    void extendAndRestart() {
        QTemporaryDir dir;
        ApplicationController app(dir.path(),clockNow);
        app.initializePractice();
        MainWindow win(app);
        win.useWorkspace(dir.path(),dir.filePath("local"));
        win.show();
        QTimer::singleShot(0,&win,[&] {
            auto *schedule = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(schedule);
            auto cleanup = qScopeGuard([schedule]{schedule->reject();});
            auto *date = schedule->findChild<QDateEdit *>("scheduleStart");
            QCOMPARE(date->date(),clockNow().date().addDays(7));
            QTimer::singleShot(0,&win,[&]{
                auto *impact = win.findChild<QDialog *>("impact");
                QVERIFY(impact);
                auto cleanup = qScopeGuard([impact]{impact->reject();});
                QVERIFY(button(*impact,"commitPlan")->isEnabled());
                button(*impact,"commitPlan")->click();
            });
            button(*schedule,"schedulePreview")->click();
        });
        button(win,"extendSchedule")->click();
        QCOMPARE(app.trainCount(),224u);
        ApplicationController next(dir.path(),clockNow);
        next.initializePractice();
        QCOMPARE(next.trainCount(),224u);
    }
    void cutoffAndNavigation() {
        QTemporaryDir dir;
        auto time = clockNow();
        ApplicationController app(dir.filePath("new"),[&time]{return time;});
        app.initializePractice();
        QVERIFY(app.trainStatus().ok());
        MainWindow win(app);
        win.useWorkspace(app.dataDirectory(), dir.filePath("local"));
        win.resize(1200,760);
        win.show();
        button(win,"waitEntry")->click();
        button(win,"chooseTrain")->click();
        QVERIFY(win.findChild<QCheckBox *>("fullTimetable")->isChecked());
        auto *book = button(win,"bookSelected");
        QVERIFY(book->isEnabled());
        time = time.addDays(1);
        QTRY_VERIFY_WITH_TIMEOUT(!book->isEnabled(),2500);
        button(win,"seatEntry")->click();
        frame(win,"nextDay");
        QCOMPARE(win.findChild<QComboBox *>("boardDay")->currentData().toDate(), time.date());
        QVERIFY(button(win,"boardBuy")->isEnabled());
        auto *viewport = win.findChild<QScrollArea *>("pageViewport");
        QVERIFY(viewport->viewport()->rect().contains(button(win,"boardBuy")->mapTo(
            viewport->viewport(),button(win,"boardBuy")->rect().bottomRight())));
    }

    void emptyWorkspace() {
        QTemporaryDir dir;
        ApplicationController app(dir.path(),clockNow);
        app.initialize();
        MainWindow win(app);
        win.useWorkspace(dir.filePath("practice"),dir.path());
        win.show();
        button(win,"searchEntry")->click();
        QVERIFY(button(win,"setupData"));
        button(win,"setupData")->click();
        QVERIFY(button(win,"newPlan"));
        QVERIFY(!QDir(dir.path()).exists("trains.json"));
        QSignalSpy choices(&win,&MainWindow::workspaceRequested);
        for (auto *action : button(win,"workspaceMenu")->menu()->actions())
            if (action->text().startsWith("内置线路")) action->trigger();
        QCOMPARE(choices.size(),1);
        QCOMPARE(choices.first().first().toString(),dir.filePath("practice"));
    }
};
QTEST_MAIN(WorkspaceTest)
#include "test_workspace.moc"
