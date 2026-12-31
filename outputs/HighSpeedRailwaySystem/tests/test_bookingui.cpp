// 通过 Qt 事件循环实际填写表单、确认、关闭、筛选和查看订单。所有状态和截图均在临时目录。
#include "BookingFixtures.h"
#include "ui/MainWindow.h"
#include "ui/Theme.h"
#include "ui/dialogs/BookingDialog.h"
#include "ui/dialogs/OrdersDialog.h"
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

using namespace bookingFixture;
using namespace rail::ui;

namespace {
bool capture(QWidget &widget, const QString &filename)
{
    QApplication::processEvents();
    const auto path = qEnvironmentVariable("RAIL_CAPTURE_DIR");
    if (path.isEmpty()) return true;
    QTemporaryDir output(QDir(path).filePath("checkout-XXXXXX"));
    if (!output.isValid()) return false;
    output.setAutoRemove(false);
    return widget.grab().save(output.filePath(filename + ".png"));
}

void fill(BookingDialog &dialog)
{
    dialog.findChild<QLineEdit *>("contactPhone")->setText("13000000009");
    dialog.findChild<QLineEdit *>("passenger1")->setText("林小满");
    dialog.findChild<QLineEdit *>("passenger2")->setText("陈星河");
}
} // namespace

class BookingUiTest : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() { theme::install(*qApp); }

    void checkout_data()
    {
        QTest::addColumn<bool>("demo");
        QTest::newRow("local") << false;
        QTest::newRow("simulation") << true;
    }

    void checkout()
    {
        QFETCH(bool, demo);
        QTemporaryDir dir;
        install(dir);
        ApplicationController app(dir.path(), now);
        app.initialize();
        auto course = ApplicationController::courseDemo();
        auto &controller = demo ? course : app;
        TrainSearchDialog search(controller);
        search.show();
        auto *results = search.findChild<QTableWidget *>("directResults");
        auto *people = search.findChild<QSpinBox *>("passengerCount");
        auto *book = search.findChild<QPushButton *>("bookSelected");
        QVERIFY(people && book && results);
        people->setValue(2);
        QVERIFY(!book->isEnabled());
        search.findChild<QPushButton *>("searchButton")->click();
        QVERIFY(book->isEnabled());
        auto before = controller.revision();
        QString id;
        QTimer::singleShot(0, &search, [&] {
            auto *dialog = search.findChild<BookingDialog *>();
            QVERIFY(dialog);
            auto close = qScopeGuard([dialog]{ dialog->reject(); });
            auto *next = dialog->findChild<QPushButton *>("bookingNext");
            auto *result = dialog->findChild<QLabel *>("orderReceipt");
            auto *error = dialog->findChild<QLabel *>("bookingError");
            auto *seats = dialog->findChild<QTableWidget *>("allocatedSeats");
            QVERIFY(next && result && error && seats);
            QVERIFY(dialog->width() < 1200 && dialog->height() < 760);
            auto *context = dialog->findChild<QLabel *>("bookingContext");
            QVERIFY(context);
            QCOMPARE(context->text().contains(controller.now().date().toString(Qt::ISODate)), demo);
            if (demo) QVERIFY(capture(*dialog, "Itinerary"));
            next->click();
            next->click();
            QVERIFY(error->isVisible());
            QCOMPARE(controller.revision(), before);
            fill(*dialog);
            QVERIFY(!error->isVisible());
            if (demo) QVERIFY(capture(*dialog, "Passengers"));
            next->click();
            QCOMPARE(seats->rowCount(), 2);
            QVERIFY(!result->isVisible());
            QVERIFY(seats->item(0, 2)->text() != seats->item(1, 2)->text());
            if (demo) QVERIFY(capture(*dialog, "Allocation"));
            next->click();
            QCOMPARE(controller.revision(), before);
            if (demo) QVERIFY(capture(*dialog, "Confirm"));
            next->click();
            QVERIFY2(result->isVisible(), qPrintable(error->text()));
            QCOMPARE(controller.revision(), before + 1);
            const auto ticket = controller.bookings().getBookingHistory().first();
            id = ticket.orderID;
            QVERIFY(result->text().contains(id));
            QCOMPARE(ticket.legs[0].seatIDs[1], seats->item(1, 2)->text());
            QCOMPARE(ticket.passengerNames[1], "陈星河");
            QCOMPARE(id.startsWith("DEMO-"), demo);
            if (demo) QVERIFY(capture(*dialog, "Ticket"));
            next->click();
        });
        QTest::mouseClick(book, Qt::LeftButton);
        QVERIFY(!id.isEmpty());
        QCOMPARE(controller.revision(), before + 1);
        QCOMPARE(results->item(0, 6)->text(), demo ? "6 张" : "4 张");
        if (!demo) {
            ApplicationController reopened(dir.path(), now);
            reopened.initialize();
            QVERIFY(reopened.bookings().findBooking(id));
            QVERIFY(!course.bookings().findBooking(id));
        } else {
            QVERIFY(!QFileInfo::exists(dir.filePath("state.json")));
            QVERIFY(!app.bookings().findBooking(id));
            QVERIFY(course.reloadTrains().ok());
            QVERIFY(course.bookings().findBooking(id));
            QVERIFY(capture(search, "AfterBooking"));
            bool displayed = false;
            QTimer::singleShot(0, &search, [&] {
                auto *orders = search.findChild<OrdersDialog *>();
                QVERIFY(orders);
                auto close = qScopeGuard([orders] { orders->reject(); });
                QCOMPARE(orders->findChild<QLabel *>("detailOrderID")->text(), id);
                QVERIFY(capture(*orders, "Orders"));
                displayed = true;
            });
            search.findChild<QPushButton *>("showOrders")->click();
            QVERIFY(displayed);
        }
    }

    void failedCommitNeverShowsReceipt()
    {
        QTemporaryDir dir;
        install(dir);
        ApplicationController app(dir.path(), now, [](const QString &) { return std::unique_ptr<QSaveFile>(); });
        app.initialize();
        TrainSearchDialog search(app);
        search.show();
        search.findChild<QSpinBox *>("passengerCount")->setValue(2);
        search.findChild<QPushButton *>("searchButton")->click();
        bool checked = false;
        QTimer::singleShot(0, &search, [&] {
            auto *dialog = search.findChild<BookingDialog *>();
            QVERIFY(dialog);
            auto close = qScopeGuard([dialog] { dialog->reject(); });
            auto *next = dialog->findChild<QPushButton *>("bookingNext");
            next->click();
            fill(*dialog);
            next->click();
            next->click();
            next->click();
            QVERIFY(dialog->findChild<QLabel *>("bookingError")->text().contains("未出票"));
            QVERIFY(!dialog->findChild<QLabel *>("orderReceipt")->isVisible());
            QVERIFY(next->isEnabled());
            QCOMPARE(app.revision(), 0);
            checked = true;
        });
        search.findChild<QPushButton *>("bookSelected")->click();
        QVERIFY(checked);
        QVERIFY(!QFileInfo::exists(dir.filePath("state.json")));
    }

    void filterAndDetails()
    {
        auto demo = ApplicationController::courseDemo();
        Order order;
        auto r = request("new", 2);
        r.legs[0].runID = "DEMO-E1";
        r.legs[0].toIndex = 4;
        r.phoneNumber = "13000000009";
        r.passengerNames = {"林小满", "陈星河"};
        QVERIFY(demo.bookings().createBooking(r, order).ok());
        OrdersDialog dialog(demo);
        dialog.show();
        auto *input = dialog.findChild<QLineEdit *>("orderKeyword");
        auto *search = dialog.findChild<QPushButton *>("findOrders");
        auto *list = dialog.findChild<QTableWidget *>("orderResults");
        auto *filter = dialog.findChild<QComboBox *>("orderStatusFilter");
        auto *sort = dialog.findChild<QComboBox *>("orderSort");
        QVERIFY(input && list && search && filter && sort);
        QCOMPARE(list->rowCount(), 9);
        QCOMPARE(dialog.findChild<QLabel *>("detailOrderID")->text(), order.orderID);
        QCOMPARE(list->currentRow(), 0);
        sort->setCurrentIndex(1);
        QVERIFY(list->item(8, 0)->text().contains(order.orderID));
        input->setText(order.phoneNumber);
        search->click();
        QCOMPARE(list->rowCount(), 1);
        input->setText("COURSE-02");
        search->click();
        QCOMPARE(dialog.findChild<QLabel *>("detailOrderID")->text(), "COURSE-02");
        filter->setCurrentIndex(2);
        QCOMPARE(list->rowCount(), 0);
        QVERIFY(!dialog.findChild<QLabel *>("detailOrderID"));
        dialog.findChild<QPushButton *>("allOrders")->click();
        QCOMPARE(list->rowCount(), 9);
    }

    void sidebarOpensMultipleLegs()
    {
        QTemporaryDir dir;
        install(dir);
        ApplicationController app(dir.path(), now);
        app.initialize();
        Order ticket;
        QVERIFY(app.bookings().createBooking(connection(), ticket).ok());
        MainWindow home(app);
        home.resize(1200, 760);
        home.show();
        auto *entry = home.findChild<QPushButton *>("ordersEntry");
        QVERIFY(entry && entry->isEnabled());
        bool opened = false;
        QTimer::singleShot(0, &home, [&] {
            auto *dialog = home.findChild<OrdersDialog *>();
            QVERIFY(dialog);
            auto close = qScopeGuard([dialog] { dialog->reject(); });
            QCOMPARE(dialog->findChildren<QFrame *>("orderLeg").size(), 2);
            QCOMPARE(dialog->findChild<QLabel *>("detailOrderID")->text(), ticket.orderID);
            QVERIFY(capture(*dialog, "Timeline"));
            opened = true;
        });
        entry->click();
        QVERIFY(opened);
    }

    void soldOutDisabled()
    {
        auto demo = ApplicationController::courseDemo();
        TrainSearchDialog search(demo);
        search.show();
        search.findChild<QCheckBox *>("fullTimetable")->setChecked(true);
        auto *results = search.findChild<QTableWidget *>("directResults");
        for (int row = 0; row < results->rowCount(); ++row) {
            results->selectRow(row);
            QCOMPARE(search.findChild<QPushButton *>("bookSelected")->isEnabled(),
                     !results->item(row, 6)->text().contains("售罄"));
        }
    }

    void modeIsolationAndCleanup()
    {
        QTemporaryDir dir;
        install(dir);
        ApplicationController app(dir.path(), now);
        app.initialize();
        Order ticket;
        QVERIFY(app.bookings().createBooking(request(), ticket).ok());
        const auto original = fixture::read(dir, "state.json");
        QString temp;
        {
            auto demo = ApplicationController::courseDemo();
            temp = demo.dataDirectory();
            QVERIFY(!demo.bookings().findBooking(ticket.orderID));
            ApplicationController wrongMode(temp, now);
            wrongMode.initialize();
            QVERIFY(!wrongMode.trainStatus().ok());
            auto input = request();
            input.legs[0].runID = "DEMO-N1";
            QVERIFY(demo.bookings().createBooking(input, ticket).ok());
            QVERIFY(!app.bookings().findBooking(ticket.orderID));
            QCOMPARE(fixture::read(dir, "state.json"), original);
        }
        QVERIFY(!QDir(temp).exists());
        QCOMPARE(fixture::read(dir, "state.json"), original);
    }
};
QTEST_MAIN(BookingUiTest)
#include "test_bookingui.moc"
