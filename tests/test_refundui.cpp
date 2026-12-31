// 使用真实控件驱动购票、核验、预览、提交、再次售票。只使用课程临时目录和测试夹具。
#include "RefundFixtures.h"
#include "ui/Theme.h"
#include "ui/dialogs/BookingDialog.h"
#include "ui/dialogs/OrdersDialog.h"
#include "ui/dialogs/RefundDialog.h"
#include "ui/dialogs/SeatInventoryDialog.h"
#include "ui/dialogs/TrainSearchDialog.h"
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScopeGuard>
#include <QSpinBox>
#include <QTableWidget>
#include <QTest>
#include <QTimer>
#include <QVariantAnimation>

using namespace refundFixture;
using namespace rail::ui;

namespace {
bool capture(QWidget &widget, const QString &name)
{
    QApplication::processEvents();
    const auto path = qEnvironmentVariable("RAIL_CAPTURE_DIR");
    if (path.isEmpty()) return true;
    QTemporaryDir folder(QDir(path).filePath("refund-XXXXXX"));
    if (!folder.isValid()) return false;
    folder.setAutoRemove(false);
    return widget.grab().save(folder.filePath(name + ".png"));
}

int cells(QTableWidget *matrix, const QString &text)
{
    return int(matrix->findItems(text, Qt::MatchExactly).size());
}

void checkout(TrainSearchDialog &search)
{
    QTimer::singleShot(0, &search, [&] {
        auto *dialog = search.findChild<BookingDialog *>();
        QVERIFY(dialog);
        auto close = qScopeGuard([dialog] { dialog->reject(); });
        auto *next = dialog->findChild<QPushButton *>("bookingNext");
        next->click();
        dialog->findChild<QLineEdit *>("contactPhone")->setText("13000000009");
        dialog->findChild<QLineEdit *>("passenger1")->setText("林小满");
        dialog->findChild<QLineEdit *>("passenger2")->setText("陈星河");
        next->click();
        next->click();
        next->click();
        QVERIFY(dialog->findChild<QLabel *>("orderReceipt")->isVisible());
    });
    search.findChild<QPushButton *>("bookSelected")->click();
}

void submitDemo(RefundDialog &dialog, ApplicationController &app)
{
    const auto before = matrix(app.trainManager());
    const auto revision = app.revision();
    auto *phone = dialog.findChild<QLineEdit *>("refundPhone");
    auto *next = dialog.findChild<QPushButton *>("refundNext");
    auto *table = dialog.findChild<QTableWidget *>("refundMatrix");
    auto *count = dialog.findChild<QLabel *>("refundAvailability");
    QVERIFY(phone && next && table && count);
    QVERIFY(capture(dialog, "RefundIdentity"));
    QCOMPARE(dialog.focusWidget(), phone);
    phone->setText("13000000009");
    QTest::keyClick(phone, Qt::Key_Return);
    QVERIFY(table->isVisible());
    QVERIFY(!next->isEnabled());
    QCOMPARE(cells(table, "待释放"), 8);
    QVERIFY(count->text().contains("6 → 8"));
    QVERIFY(capture(dialog, "RefundPreview"));
    dialog.findChild<QComboBox *>("refundView")->setCurrentIndex(1);
    QCOMPARE(cells(table, "预计空闲"), 8);
    QCOMPARE(cells(table, "已释放"), 0);
    QCOMPARE(app.revision(), revision);
    QCOMPARE(matrix(app.trainManager()), before);
    QVERIFY(capture(dialog, "RefundProjected"));
    dialog.findChild<QCheckBox *>("refundConsent")->click();
    QVERIFY(next->isEnabled());
    QTest::mouseClick(next, Qt::LeftButton);
    QCOMPARE(app.revision(), revision + 1);
    QCOMPARE(cells(table, "已释放"), 8);
    QVERIFY(dialog.findChild<QLabel *>("refundReceipt"));
    QTRY_VERIFY(!dialog.findChild<QVariantAnimation *>("refundAnimation"));
    QVERIFY(count->text().contains("8 张"));
    QVERIFY(capture(dialog, "RefundReceipt"));
    next->click();
}

void openDemoOrder(TrainSearchDialog &search, ApplicationController &app, const QString &id)
{
    QTimer::singleShot(0, &search, [&] {
        auto *orders = search.findChild<OrdersDialog *>();
        QVERIFY(orders);
        auto close = qScopeGuard([orders] { orders->reject(); });
        auto *button = orders->findChild<QPushButton *>("requestRefund");
        QVERIFY(button->isEnabled());
        QCOMPARE(orders->findChild<QLabel *>("detailOrderID")->text(), id);
        QTimer::singleShot(0, orders, [&] {
            auto *dialog = orders->findChild<RefundDialog *>();
            QVERIFY(dialog);
            auto cancel = qScopeGuard([dialog] { dialog->reject(); });
            submitDemo(*dialog, app);
        });
        button->click();
        QVERIFY(!button->isEnabled());
        QVERIFY(orders->findChild<QLabel *>("refundReason")->text().contains("已退票"));
        const auto returned = app.bookings().findBooking(id).value();
        QVERIFY(returned.refund);
        QVERIFY(orders->findChild<QLabel *>("historyRefundID")->text().contains(returned.refund->refundID));
        QCOMPARE(orders->findChild<QTableWidget *>("orderResults")->item(0, 4)->text(), "已退票");
        QVERIFY(capture(*orders, "RefundHistory"));
    });
    search.findChild<QPushButton *>("showOrders")->click();
}
} // namespace

class RefundUiTest : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() { theme::install(*qApp); }

    void demoRoundTrip()
    {
        QTemporaryDir local;
        install(local);
        ApplicationController formal(local.path(), now);
        formal.initialize();
        buy(formal);
        const auto saved = fixture::read(local, "state.json");
        QString path;
        {
            auto demo = ApplicationController::courseDemo();
            path = demo.dataDirectory();
            TrainSearchDialog search(demo);
            search.show();
            search.findChild<QSpinBox *>("passengerCount")->setValue(2);
            search.findChild<QPushButton *>("searchButton")->click();
            auto *table = search.findChild<QTableWidget *>("directResults");
            QCOMPARE(table->item(0, 6)->text(), "8 张");
            checkout(search);
            QCOMPARE(table->item(0, 6)->text(), "6 张");
            const auto order = demo.bookings().getBookingHistory().first();
            QVERIFY(capture(search, "RefundBefore"));
            openDemoOrder(search, demo, order.orderID);
            QCOMPARE(table->item(0, 6)->text(), "8 张");
            QVERIFY(capture(search, "RefundAfter"));
            QTimer::singleShot(0, &search, [&] {
                auto *dialog = search.findChild<SeatInventoryDialog *>();
                QVERIFY(dialog);
                auto close = qScopeGuard([dialog] { dialog->reject(); });
                QVERIFY(dialog->findChild<QLabel *>("inventoryCount")->text().contains("8 / 10"));
                QVERIFY(capture(*dialog, "RefundInventory"));
            });
            search.findChild<QPushButton *>("showInventory")->click();
            checkout(search);
            QCOMPARE(table->item(0, 6)->text(), "6 张");
            const auto resale = demo.bookings().getBookingHistory().first();
            QVERIFY(resale.orderID != order.orderID);
            QCOMPARE(resale.legs.first().seatIDs, order.legs.first().seatIDs);
            QCOMPARE(demo.orderCount(), 10u);
            QCOMPARE(demo.revision(), 11);
            QVERIFY(capture(search, "RefundResale"));
        }
        QVERIFY(!QFileInfo::exists(path));
        QCOMPARE(fixture::read(local, "state.json"), saved);
        QCOMPARE(formal.revision(), 1);
    }

    void wrongPhoneAndCancel()
    {
        auto app = ApplicationController::courseDemo();
        RefundDialog dialog(app, "COURSE-01");
        dialog.show();
        auto *phone = dialog.findChild<QLineEdit *>("refundPhone");
        auto *next = dialog.findChild<QPushButton *>("refundNext");
        phone->setText("13000000009");
        next->click();
        QVERIFY(dialog.findChild<QLabel *>("refundError")->text().contains("手机号"));
        QVERIFY(!dialog.findChild<QTableWidget *>("refundMatrix")->isVisible());
        phone->setText("13000000001");
        next->click();
        auto *table = dialog.findChild<QTableWidget *>("refundMatrix");
        QCOMPARE(cells(table, "待释放"), 1);
        QVERIFY(table->item(0, 4)->text().contains("占用"));
        QVERIFY(capture(dialog, "RefundAdjacent"));
        dialog.findChild<QPushButton *>("refundBack")->click();
        QTest::keyClick(phone, Qt::Key_Escape);
        QCOMPARE(app.revision(), 8);
    }

    // 使用内置样例确认相邻两笔共用的物理席位不会被整段清空。
    void adjacentCourseOrders()
    {
        auto app = ApplicationController::courseDemo(false);
        const auto order = app.bookings().findBooking("COURSE-01");
        QVERIFY(order);
        const auto &leg = order->legs.first();
        const auto plan = app.trainManager().findTrain(leg.runID);
        QVERIFY(plan);
        const auto belongs = [&](const Train &train) -> QVector<QString> {
            for (const auto &seat : train.seats)
                if (seat.seatID == leg.seatIDs.first()) return seat.occupiedByOrderID;
            return {};
        };
        const auto before = belongs(*plan);
        QCOMPARE(before.at(0), "COURSE-01");
        QCOMPARE(before.at(1), "COURSE-02");
        BookingLeg overlap{leg.runID, 0, 2, QDate(2026,12,20), {}, leg.seatIDs};
        SeatAllocationPlan proposed;
        QVERIFY(!app.bookings().previewSeats(overlap, 1, proposed).ok());
        QCOMPARE(app.revision(), 8);

        RefundDialog dialog(app, order->orderID);
        dialog.show();
        dialog.findChild<QLineEdit *>("refundPhone")->setText(order->phoneNumber);
        auto *next = dialog.findChild<QPushButton *>("refundNext");
        next->click();
        QVERIFY(capture(dialog, "AdjacentBefore"));
        auto *consent = dialog.findChild<QCheckBox *>("refundConsent");
        QVERIFY(consent->isVisible());
        consent->click();
        next->click();
        QVERIFY(dialog.findChild<QLabel *>("refundReceipt"));
        QVERIFY(capture(dialog, "AdjacentReleased"));
        auto expected = before;
        expected[0].clear();
        QCOMPARE(belongs(app.trainManager().findTrain(leg.runID).value()), expected);
        QVERIFY(occupiesInventory(app.bookings().findBooking("COURSE-02")->status));
    }

    void failedCommit()
    {
        QTemporaryDir dir;
        install(dir);
        bool fail = false;
        ApplicationController app(dir.path(), now, [&](const QString &path) {
            return fail ? nullptr : std::make_unique<QSaveFile>(path);
        });
        app.initialize();
        const auto order = buy(app);
        RefundDialog dialog(app, order.orderID);
        dialog.show();
        auto *next = dialog.findChild<QPushButton *>("refundNext");
        dialog.findChild<QLineEdit *>("refundPhone")->setText(order.phoneNumber);
        next->click();
        dialog.findChild<QCheckBox *>("refundConsent")->click();
        fail = true;
        next->click();
        QVERIFY(dialog.findChild<QLabel *>("refundError")->text().contains("未退票"));
        QVERIFY(!dialog.findChild<QLabel *>("refundReceipt"));
        QCOMPARE(cells(dialog.findChild<QTableWidget *>("refundMatrix"), "待释放"), 3);
        QCOMPARE(app.revision(), 1);
        fail = false;
        next->click();
        QCOMPARE(app.revision(), 2);
    }

    void multiLegAndAnimationsOff()
    {
        QTemporaryDir dir;
        install(dir);
        ApplicationController app(dir.path(), now);
        app.initialize();
        auto settings = app.settings();
        settings.animationEnabled = false;
        QVERIFY(app.saveSettings(settings).ok());
        const auto order = buy(app, connection());
        RefundDialog dialog(app, order.orderID);
        dialog.show();
        auto *next = dialog.findChild<QPushButton *>("refundNext");
        dialog.findChild<QLineEdit *>("refundPhone")->setText(order.phoneNumber);
        next->click();
        auto *leg = dialog.findChild<QComboBox *>("refundLeg");
        auto *table = dialog.findChild<QTableWidget *>("refundMatrix");
        QCOMPARE(leg->count(), 2);
        QCOMPARE(cells(table, "待释放"), 4);
        leg->setCurrentIndex(1);
        QCOMPARE(cells(table, "待释放"), 2);
        QVERIFY(capture(dialog, "RefundTransfer"));
        dialog.findChild<QCheckBox *>("refundConsent")->click();
        next->click();
        QVERIFY(!dialog.findChild<QVariantAnimation *>("refundAnimation"));
        QCOMPARE(cells(table, "已释放"), 2);
        leg->setCurrentIndex(0);
        QCOMPARE(cells(table, "已释放"), 4);
        QVERIFY(!ApplicationController::courseDemo(false).settings().animationEnabled);
    }

    void departedButtonDisabled()
    {
        QTemporaryDir dir;
        install(dir);
        auto time = now();
        ApplicationController app(dir.path(), [&] { return time; });
        app.initialize();
        buy(app);
        time = inventoryFixture::run().stations.first().departureTime;
        OrdersDialog dialog(app);
        dialog.show();
        QVERIFY(!dialog.findChild<QPushButton *>("requestRefund")->isEnabled());
        QVERIFY(dialog.findChild<QLabel *>("refundReason")->text().contains("发车"));
    }
};
QTEST_MAIN(RefundUiTest)
#include "test_refundui.moc"
