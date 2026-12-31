// 串联真实存储、管理器、查询服务和设置，重复构造控制器模拟重启。
#include "JsonFixtures.h"
#include "infrastructure/ApplicationController.h"
#include "managers/SeatAllocator.h"

#include <QTest>

using namespace rail;
using Code = ServiceResult::Code;

class ControllerTest : public QObject {
    Q_OBJECT

private slots:
    void firstRunDoesNotCreateBusinessData()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        ApplicationController app(dir.path());
        app.initialize();
        QCOMPARE(app.trainStatus().code, Code::NotFound);
        QVERIFY(app.settingsStatus().ok());
        QCOMPARE(app.trainCount(), 0u);
        QVERIFY(QDir(dir.path()).entryList(QDir::Files).isEmpty());
    }

    void managerSaveAndRestart()
    {
        QTemporaryDir dir;
        QVERIFY(fixture::write(dir, "trains.json", fixture::trains({fixture::train()})));
        {
            ApplicationController app(dir.path());
            app.initialize();
            QVERIFY(app.trainStatus().ok());
            auto train = app.trainManager().findTrain("night-1");
            QVERIFY(train);
            train->trainNumber = "D99";
            QVERIFY(app.trainManager().updateTrain(*train).ok());
            QVERIFY(app.saveTrains().ok());
            auto settings = app.settings();
            settings.animationEnabled = false;
            settings.showSeconds = false;
            settings.maxSearchResults = 5;
            QVERIFY(app.saveSettings(settings).ok());
        }
        ApplicationController restarted(dir.path());
        restarted.initialize();
        QVERIFY(!restarted.settings().animationEnabled && !restarted.settings().showSeconds);
        QCOMPARE(restarted.settings().maxSearchResults, 5);
        QCOMPARE(restarted.stationNames(), QStringList({"甲站", "乙站", "丙站"}));
        QVector<TrainSearchResult> rows;
        QVERIFY(restarted.search({"甲站", "丙站", QDate(2026, 12, 20)},
                                 TrainSortMode::Duration, rows).ok());
        QCOMPARE(rows.size(), 1);
        QCOMPARE(rows.first().trainNumber, QString("D99"));
        QCOMPARE(rows.first().durationMinutes, 70.0);
        QCOMPARE(rows.first().totalFare, 3000);
    }

    void failedRefreshKeepsPreviousList()
    {
        QTemporaryDir dir;
        auto train = fixture::train();
        QVERIFY(fixture::write(dir, "trains.json", fixture::trains({train})));
        ApplicationController app(dir.path());
        app.initialize();
        train.insert("runID", "new");
        const auto broken = fixture::trains({train, train});
        QVERIFY(fixture::write(dir, "trains.json", broken));
        QCOMPARE(app.reloadTrains().code, Code::DuplicateID);
        QCOMPARE(app.trainCount(), 1u);
        QVERIFY(app.trainManager().findTrain("night-1"));
        QVERIFY(!app.trainManager().findTrain("new"));
        QVERIFY(!app.saveTrains().ok());
        QCOMPARE(fixture::read(dir, "trains.json"), broken);
        QVERIFY(fixture::write(dir, "trains.json", fixture::trains({train})));
        QVERIFY(app.reloadTrains().ok());
        QVERIFY(app.trainManager().findTrain("new"));
        QVERIFY(!app.trainManager().findTrain("night-1"));
    }

    void invalidSettingsDoNotBlockTrains()
    {
        QTemporaryDir dir;
        const auto bytes = fixture::trains({fixture::train()});
        QVERIFY(fixture::write(dir, "trains.json", bytes));
        QVERIFY(fixture::write(dir, "settings.json", "{"));
        ApplicationController app(dir.path());
        app.initialize();
        QVERIFY(!app.settingsStatus().ok());
        QVERIFY(app.trainStatus().ok());
        QCOMPARE(app.trainCount(), 1u);
        auto changed = app.settings();
        changed.animationEnabled = false;
        QVERIFY(!app.saveSettings(changed).ok());
        QVERIFY(app.settings().animationEnabled);
        QCOMPARE(fixture::read(dir, "settings.json"), QByteArray("{"));
        QCOMPARE(fixture::read(dir, "trains.json"), bytes);
    }

    void suggestedQueryUsesOneRun()
    {
        QTemporaryDir dir;
        auto other = fixture::train();
        other.insert("runID", "other");
        auto stops = other.value("stations").toArray();
        auto end = stops.last().toObject();
        end.insert("stationName", "丁站");
        stops[2] = end;
        other.insert("stations", stops);
        QVERIFY(fixture::write(dir, "trains.json", fixture::trains({fixture::train(), other})));
        ApplicationController app(dir.path());
        app.initialize();
        const auto query = app.suggestedQuery();
        QCOMPARE(query.startStation, QString("甲站"));
        QCOMPARE(query.endStation, QString("丙站"));
        QCOMPARE(query.serviceDate, QDate(2026, 12, 20));
        QCOMPARE(query.seatClass, SeatClass::Second);
    }

    void pendingStateBlocksInventory_data()
    {
        QTest::addColumn<QByteArray>("state");
        QTest::newRow("empty") << QByteArray("");
        QTest::newRow("unknown-version") << QByteArray(R"({"schemaVersion":5})");
        QTest::newRow("orders") << QByteArray(R"({"schemaVersion":1,"orders":[{}]})");
    }

    void pendingStateBlocksInventory()
    {
        QFETCH(QByteArray, state);
        QTemporaryDir dir;
        const auto bytes = fixture::trains({fixture::train()});
        QVERIFY(fixture::write(dir, "trains.json", bytes));
        QVERIFY(fixture::write(dir, "state.json", state));
        ApplicationController app(dir.path());
        app.initialize();
        QCOMPARE(app.trainStatus().code, Code::InventoryUnavailable);
        QVERIFY(app.trainStatus().message.contains("state.json"));
        QCOMPARE(app.trainCount(), 0u);
        QVector<TrainSearchResult> rows;
        const TrainSearchQuery query{"甲站", "丙站", QDate(2026, 12, 20)};
        QCOMPARE(app.search(query, TrainSortMode::Availability, rows).code, Code::InventoryUnavailable);
        SeatInventoryView inventory;
        QVERIFY(!app.inventory("night-1", 0, 2, SeatClass::Second, inventory).ok());
        QVERIFY(!app.saveTrains().ok());
        QVERIFY(app.saveSettings(app.settings()).ok());
        QCOMPARE(fixture::read(dir, "state.json"), state);
        QCOMPARE(fixture::read(dir, "trains.json"), bytes);
    }

    void pendingStateAppearsAfterStartup()
    {
        QTemporaryDir dir;
        QVERIFY(fixture::write(dir, "trains.json", fixture::trains({fixture::train()})));
        ApplicationController app(dir.path());
        app.initialize();
        const auto query = app.suggestedQuery();
        QVector<TrainSearchResult> rows;
        QVERIFY(app.search(query, TrainSortMode::Availability, rows).ok());
        QCOMPARE(rows.first().availableSeatCount, 1);
        QVERIFY(fixture::write(dir, "state.json", "unknown"));
        rows.clear();
        QCOMPARE(app.search(query, TrainSortMode::Availability, rows).code, Code::InventoryUnavailable);
        QVERIFY(rows.isEmpty());
        QVERIFY(!app.reloadTrains().ok());
        QCOMPARE(app.trainCount(), 1u);
    }

    void demoLoadsIsolatedOrders()
    {
        auto demo = ApplicationController::courseDemo();
        QVERIFY2(demo.trainStatus().ok(), qPrintable(demo.trainStatus().message));
        QVERIFY(demo.isDemo());
        QCOMPARE(demo.trainCount(), 9u);
        QVERIFY(!demo.saveSettings(demo.settings()).ok());
        QVERIFY(!demo.saveTrains().ok());
        auto query = demo.suggestedQuery();
        QVector<TrainSearchResult> rows;
        QVERIFY(demo.search(query, TrainSortMode::Availability, rows).ok());
        QCOMPARE(rows.size(), 2);
        QCOMPARE(rows.first().availableSeatCount, 8);
        QCOMPARE(rows.last().availableSeatCount, 5);
        QCOMPARE(rows.last().durationMinutes, 92.0);
        query.passengerCount = 6;
        QVERIFY(demo.search(query, TrainSortMode::DepartureTime, rows).ok());
        QCOMPARE(rows.size(), 1);
        query.mode = TrainSearchMode::Timetable;
        QVERIFY(demo.search(query, TrainSortMode::Availability, rows).ok());
        QCOMPARE(rows.size(), 3);
        QCOMPARE(rows.last().availableSeatCount, 0);
        QVERIFY(!rows.last().satisfiesPassengerCount);
        query.serviceDate = query.serviceDate.addDays(1);
        QVERIFY(demo.search(query, TrainSortMode::Availability, rows).ok());
        QCOMPARE(rows.size(), 1);
        QCOMPARE(rows.first().runID, QString("DEMO-N2"));
        QCOMPARE(rows.first().availableSeatCount, 10);
    }

    void inventoryViewTracksIntervalAndClass()
    {
        auto demo = ApplicationController::courseDemo();
        SeatInventoryView view;
        QVERIFY(demo.inventory("DEMO-N1", 0, 4, SeatClass::Second, view).ok());
        QCOMPARE(view.rows.size(), 10);
        QCOMPARE(view.rows.first().owners, QVector<int>({1, 2, 2, 0}));
        QCOMPARE(view.availableSeatCount, 5);
        QVERIFY(!view.rows.first().available);
        QVERIFY(demo.inventory("DEMO-N1", 3, 4, SeatClass::Second, view).ok());
        QCOMPARE(view.availableSeatCount, 7);
        QVERIFY(view.rows.first().available);
        QVERIFY(demo.inventory("DEMO-N1", 0, 4, SeatClass::First, view).ok());
        QCOMPARE(view.availableSeatCount, 3);
        QVERIFY(!demo.inventory("missing", 0, 1, SeatClass::Second, view).ok());
        QVERIFY(!demo.inventory("DEMO-N1", 1, 1, SeatClass::Second, view).ok());
    }

    void filterThenSortThenLimit()
    {
        QTemporaryDir dir;
        auto larger = fixture::train();
        larger.insert("runID", "larger");
        auto seats = larger.value("seats").toArray();
        auto second = seats.first().toObject();
        second.insert("seatID", "1-2A");
        second.insert("rowNumber", 2);
        seats.append(second);
        larger.insert("seats", seats);
        QVERIFY(fixture::write(dir, "trains.json", fixture::trains({fixture::train(), larger})));
        ApplicationController app(dir.path());
        app.initialize();
        auto settings = app.settings();
        settings.maxSearchResults = 1;
        QVERIFY(app.saveSettings(settings).ok());
        auto query = app.suggestedQuery();
        QVector<TrainSearchResult> rows;
        QVERIFY(app.search(query, TrainSortMode::Availability, rows).ok());
        QCOMPARE(rows.size(), 1);
        QCOMPARE(rows.first().runID, "larger");
        query.passengerCount = 2;
        QVERIFY(app.search(query, TrainSortMode::DepartureTime, rows).ok());
        QCOMPARE(rows.size(), 1);
        QCOMPARE(rows.first().runID, "larger");
    }

    void committedInventoryIsNotSavedOrSilentlyCleared()
    {
        QTemporaryDir dir;
        QVERIFY(fixture::write(dir, "trains.json", fixture::trains({fixture::train()})));
        ApplicationController app(dir.path());
        app.initialize();
        SeatAllocationPlan plan;
        const auto train = app.trainManager().findTrain("night-1").value();
        QVERIFY(SeatAllocator::allocateSeats(train, {0, 2, 1, {}}, plan).ok());
        QVERIFY(SeatAllocator::reserveSeats(app.trainManager(), {plan}, "owner").ok());
        QVector<TrainSearchResult> rows;
        QVERIFY(app.search(app.suggestedQuery(), TrainSortMode::Fare, rows).ok());
        QVERIFY(rows.isEmpty());
        QVERIFY(app.saveTrains().ok());
        const auto bytes = fixture::read(dir, "trains.json");
        QVERIFY(!bytes.contains("owner") && !bytes.contains("occupiedByOrderID"));
        QCOMPARE(app.reloadTrains().code, Code::InUse);
        QCOMPARE(app.trainManager().findTrain("night-1")->seats.first().occupiedByOrderID,
                 QStringList({"owner", "owner"}));
    }

    void sortBeforeLimiting()
    {
        QTemporaryDir dir;
        auto lower = fixture::train();
        lower.insert("runID", "cheaper");
        auto fares = lower.value("segmentFares").toArray();
        fares[0] = QJsonObject{{"second", 100}, {"first", 200}};
        lower.insert("segmentFares", fares);
        QVERIFY(fixture::write(dir, "trains.json", fixture::trains({fixture::train(), lower})));
        ApplicationController app(dir.path());
        app.initialize();
        auto settings = app.settings();
        settings.maxSearchResults = 1;
        QVERIFY(app.saveSettings(settings).ok());
        QVector<TrainSearchResult> rows;
        QVERIFY(app.search({"甲站", "丙站", QDate(2026, 12, 20)}, TrainSortMode::Fare, rows).ok());
        QCOMPARE(rows.size(), 1);
        QCOMPARE(rows.first().runID, QString("cheaper"));
    }
};

QTEST_APPLESS_MAIN(ControllerTest)
#include "test_controller.moc"
