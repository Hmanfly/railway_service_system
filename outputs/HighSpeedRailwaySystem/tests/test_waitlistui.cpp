// 真实 Widgets 走查询、两次入队、正式退票、等待定时器、查看凭证与查日志。
#include "WaitFixtures.h"
#include "ui/MainWindow.h"
#include "ui/Theme.h"
#include "ui/dialogs/OperationLogsDialog.h"
#include "ui/dialogs/OrdersDialog.h"
#include "ui/dialogs/RefundDialog.h"
#include "ui/dialogs/SeatInventoryDialog.h"
#include "ui/dialogs/TrainSearchDialog.h"
#include "ui/dialogs/WaitlistDialog.h"
#include "ui/dialogs/WaitRequestDialog.h"
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QDateEdit>
#include <QLineEdit>
#include <QPushButton>
#include <QScopeGuard>
#include <QSpinBox>
#include <QTableWidget>
#include <QTest>

using namespace waitFixture;
using namespace rail::ui;
namespace {
bool capture(QWidget &widget, const QString &name)
{
    QApplication::processEvents();
    const auto path = qEnvironmentVariable("RAIL_CAPTURE_DIR");
    if (path.isEmpty()) return true;
    QTemporaryDir dir(QDir(path).filePath("wait-XXXXXX"));
    if (!dir.isValid()) return false;
    dir.setAutoRemove(false);
    return widget.grab().save(dir.filePath(name + ".png"));
}

void enqueue(TrainSearchDialog &search, int group)
{
    QTimer::singleShot(0, &search, [&] {
        auto *dialog = search.findChild<WaitRequestDialog *>();
        QVERIFY(dialog);
        auto close = qScopeGuard([dialog] { dialog->reject(); });
        QCOMPARE(dialog->focusWidget(), dialog->findChild<QLineEdit *>("waitNames"));
        dialog->findChild<QPushButton *>(QString("sample%1").arg(group))->click();
        auto *send = dialog->findChild<QPushButton *>("submitWait");
        send->click();
        QCOMPARE(send->text(), "确认加入候补");
        if (group == 1) QVERIFY(capture(*dialog, "WaitQuote"));
        QTimer::singleShot(0, &search, [&] {
            auto *queue = search.findChild<WaitlistDialog *>();
            QVERIFY(queue);
            auto back = qScopeGuard([queue] { queue->reject(); });
            QCOMPARE(queue->findChild<QTableWidget *>("waitRows")->rowCount(), group);
            if (group == 2) QVERIFY(capture(*queue, "WaitQueue"));
        });
        close.dismiss();
        send->click();
    });
    search.findChild<QPushButton *>("joinWaitlist")->click();
}

void inventory(ApplicationController &app, int seats, const QString &name)
{
    SeatInventoryView view;
    QVERIFY(app.inventory("DEMO-S1", 0, 4, SeatClass::Second, view).ok());
    QCOMPARE(view.availableSeatCount, seats);
    SeatInventoryDialog dialog(app, view);
    dialog.show();
    QVERIFY(capture(dialog, name));
}
} // namespace

class WaitUiTest : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() { theme::install(*qApp); }

    void demo()
    {
        auto app = ApplicationController::courseDemo();
        TrainSearchDialog search(app);
        search.show();
        search.findChild<QSpinBox *>("passengerCount")->setValue(2);
        search.findChild<QCheckBox *>("fullTimetable")->click();
        auto *table = search.findChild<QTableWidget *>("directResults");
        table->selectRow(table->findItems("G815", Qt::MatchExactly).first()->row());
        QVERIFY(!search.findChild<QPushButton *>("bookSelected")->isEnabled());
        QVERIFY(search.findChild<QPushButton *>("joinWaitlist")->isEnabled());
        QVERIFY(capture(search, "WaitSoldOut"));
        enqueue(search, 1);
        enqueue(search, 2);
        QCOMPARE(app.waitlist().getWaitingList().size(), 2);
        inventory(app, 0, "WaitBefore");
        WaitlistDialog center(app);
        center.show();
        RefundDialog refundDialog(app, "COURSE-08");
        refundDialog.show();
        refundDialog.findChild<QLineEdit *>("refundPhone")->setText("13000000008");
        auto *next = refundDialog.findChild<QPushButton *>("refundNext");
        next->click();
        refundDialog.findChild<QCheckBox *>("refundConsent")->click();
        next->click();
        refundDialog.close();
        QCOMPARE(app.pendingCount(), 1);
        QVERIFY(capture(center, "WaitPending"));
        inventory(app, 10, "WaitReleased");
        QTRY_COMPARE_WITH_TIMEOUT(app.pendingCount(), 0, 8500);
        QCOMPARE(app.orderCount(), 10u);
        QVERIFY(center.findChild<QLabel *>("scanTrace")->text().contains("扫描回放"));
        QVERIFY(capture(center, "WaitScan"));
        QTRY_VERIFY(!center.findChild<QLabel *>("scanTrace")->text().contains("扫描回放"));
        QVERIFY(center.findChild<QLabel *>("waitReceipt"));
        QVERIFY(center.findChild<QLabel *>("assignedSeats")->text().contains("01-"));
        QVERIFY(search.findChild<QLabel *>("waitNotice")->text().contains("已兑现"));
        QVERIFY(capture(center, "WaitReceipt"));
        inventory(app, 6, "WaitAfter");
        auto first = app.waitlist().history().first();
        auto revision = app.revision();
        center.findChild<QPushButton *>("reloadDemo")->click();
        QCOMPARE(app.revision(), revision);
        QCOMPARE(app.waitlist().findWaitOrder(first.waitID)->fulfilledOrderID, first.fulfilledOrderID);
        QTimer::singleShot(0, &center, [&] {
            auto *orders = center.findChild<OrdersDialog *>();
            QVERIFY(orders);
            auto close = qScopeGuard([orders]{ orders->reject(); });
            QCOMPARE(orders->findChild<QLabel *>("detailOrderID")->text(), first.fulfilledOrderID);
            QVERIFY(capture(*orders, "WaitOrder"));
        });
        center.findChild<QPushButton *>("viewFulfilled")->click();
        OperationLogsDialog logs(app);
        logs.show();
        auto *rows = logs.findChild<QTableWidget *>("logRows");
        QCOMPARE(rows->rowCount(), 6);
        QCOMPARE(rows->editTriggers(), QAbstractItemView::NoEditTriggers);
        QVERIFY(capture(logs, "WaitLogs"));
        logs.findChild<QLineEdit *>("logKeyword")->setText(first.waitID);
        QCOMPARE(rows->rowCount(), 2);
        logs.findChild<QComboBox *>("logSort")->setCurrentIndex(1);
        QVERIFY(rows->item(0, 1)->text().contains("提交"));
        logs.findChild<QComboBox *>("logType")->setCurrentIndex(1 + int(OperationType::Fulfilled));
        QCOMPARE(rows->rowCount(), 1);
        QVERIFY(logs.findChild<QLabel *>("logDetail")->text().contains(first.fulfilledOrderID));
    }

    void manualContinuation()
    {
        auto app = ApplicationController::courseDemo(false);
        QVector<TrainSearchResult> results;
        TrainSearchQuery q{"云港东", "星川", QDate(2026,12,20), SeatClass::Second, 2, TrainSearchMode::Timetable};
        QVERIFY(app.search(q, TrainSortMode::DepartureTime, results).ok());
        QCOMPARE(results.at(1).trainNumber, "G815");
        WaitRequestDialog dialog(app, results.at(1), SeatClass::Second, 2);
        dialog.show();
        dialog.findChild<QComboBox *>("continueTo")->setCurrentText("岚城南");
        // 当天同车续乘不是换乘，选择次日另一运行实例。
        dialog.findChild<QDateEdit *>()->setDate({2026,12,21});
        dialog.findChild<QPushButton *>("appendWaitLeg")->click();
        QCOMPARE(dialog.findChild<QTableWidget *>("waitLegs")->rowCount(), 2);
        dialog.findChild<QPushButton *>("sample1")->click();
        auto *submit = dialog.findChild<QPushButton *>("submitWait");
        submit->click();
        QVERIFY(capture(dialog, "WaitTransfer"));
        submit->click();
        QCOMPARE(app.waitlist().getWaitingList().first().expectedLegCount, 2);
        release(app, app.bookings().findBooking("COURSE-08").value());
        QVERIFY(app.processWaitlist().ok());
        WaitlistDialog center(app);
        center.show();
        QVERIFY(!center.findChild<QLabel *>("scanTrace")->text().contains("扫描回放"));
        QCOMPARE(center.findChildren<QLabel *>("assignedSeats").size(), 2);
    }

    void cancellationAndCountdown()
    {
        QTemporaryDir dir;
        install(dir);
        auto time = now();
        ApplicationController app(dir.path(), [&]{ return time; });
        app.initialize();
        QVERIFY(app.demoPassengers(0).first.isEmpty());
        buy(app, request("all", 6));
        auto w = join(app);
        WaitlistDialog dialog(app);
        dialog.show();
        auto *phone = dialog.findChild<QLineEdit *>("cancelPhone");
        auto *cancel = dialog.findChild<QPushButton *>("cancelWait");
        auto *clock = dialog.findChild<QLabel *>("waitClock");
        time = time.addSecs(10);
        QTRY_VERIFY(clock->text().contains("01:59:50"));
        phone->setText("000");
        cancel->click();
        QCOMPARE(app.waitlist().getWaitingList().size(), 1);
        phone->setText(w.phoneNumber);
        cancel->click();
        QVERIFY(!cancel->isVisible());
        QVERIFY(app.waitlist().getWaitingList().isEmpty());
        QCOMPARE(app.waitlist().history().first().status, WaitStatus::CANCELLED);
    }

    void desktop_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::newRow("compact") << QSize(1200, 760);
        QTest::newRow("normal") << QSize(1440, 900);
    }
    void desktop()
    {
        QFETCH(QSize, size);
        QTemporaryDir dir;
        install(dir);
        ApplicationController app(dir.path(), now);
        app.initialize();
        MainWindow window(app);
        window.resize(size);
        window.show();
        QApplication::processEvents();
        QCOMPARE(window.size(), size);
        for (const auto &id : {"waitEntry","logEntry"}) {
            auto *entry = window.findChild<QPushButton *>(id);
            QVERIFY(entry->isEnabled());
            QTimer::singleShot(0, &window, [&] {
                auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                QVERIFY(dialog);
                auto close = qScopeGuard([dialog] { dialog->reject(); });
                QVERIFY(dialog->width() < size.width() && dialog->height() < size.height());
            });
            entry->setFocus();
            QTest::keyClick(entry, Qt::Key_Space);
        }
    }
};
QTEST_MAIN(WaitUiTest)
#include "test_waitlistui.moc"
