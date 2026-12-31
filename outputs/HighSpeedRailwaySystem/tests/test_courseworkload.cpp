// 仅记录实测耗时，不以某台机器的绝对速度作为业务断言。
#include "StatisticsFixtures.h"
#include "ui/Theme.h"
#include "ui/MainWindow.h"
#include "ui/dialogs/OrdersDialog.h"
#include "ui/pages/TrainManagementPage.h"
#include <QPushButton>
#include <QSysInfo>
#include <QTableWidget>
#include <QtTest>
#ifdef Q_OS_MACOS
#include <mach/mach.h>
#include <sys/resource.h>
#endif
using namespace sf;
using namespace rail::ui;
namespace {
qint64 resident()
{
#ifdef Q_OS_MACOS
    mach_task_basic_info_data_t info{};
    mach_msg_type_number_t n=MACH_TASK_BASIC_INFO_COUNT;
    if (task_info(mach_task_self(),MACH_TASK_BASIC_INFO,reinterpret_cast<task_info_t>(&info),&n)==KERN_SUCCESS)
        return qint64(info.resident_size/1024);
#endif
    return -1;
}
}
class CourseWorkload:public QObject {
    Q_OBJECT
private slots:
    void initTestCase(){theme::install(*qApp);}
    void network() {
        QTemporaryDir dir;
        QVector<Train> runs;
        for (int i=0;i<180;++i) {
            auto t=train(QString::number(700+i),{"A","Hub","D"},90+i%30,35);
            if (i>=100) t=train(QString::number(700+i),{"D","E","Z"},210+i%25,30);
            runs.append(t);
        }
        QElapsedTimer timer;
        timer.start();
        QVERIFY(JsonDataStore(dir.path()).saveTrains(runs).ok());
        const auto saveUs = timer.nsecsElapsed() / 1000;
        ApplicationController app(dir.path(),clockNow);
        timer.restart();
        app.initialize();
        auto load=timer.restart();
        QCOMPARE(app.trainCount(),180u);
        for (int i=0;i<80;++i) buy(app,path(700+i,QString("order-%1").arg(i),6));
        for (int i=0;i<50;++i) join(app,path(700+i,QString("waiting-%1").arg(i),2));
        auto seed=timer.restart();
        ApplicationController cold(dir.path(),clockNow);
        cold.initialize();
        auto restore=timer.restart();
        QCOMPARE(cold.orderCount(),80u);
        const auto pending = cold.waitlist().getWaitingList();
        QCOMPARE(pending.size(),50);
        WaitlistManager rebuilt;
        timer.restart();
        QVERIFY(rebuilt.restore(pending, 51).ok());
        const auto queueUs = timer.nsecsElapsed() / 1000;
        QCOMPARE(rebuilt.getWaitingCount(),50);

        // 前 80 趟用于满座订单，选择首趟未预订车次测量成功分配。
        const auto run = cold.trainManager().findTrain("780");
        QVERIFY(run);
        SeatAllocationPlan plan;
        timer.restart();
        QVERIFY(SeatAllocator::allocateSeats(*run, {0, 2, 2, {}}, plan).ok());
        const auto seatsUs = timer.nsecsElapsed() / 1000;
        QCOMPARE(plan.selectedSeatIDs.size(),2);

        const auto day = runs.first().serviceDate;
        QVector<TrainSearchResult> direct;
        timer.restart();
        QVERIFY(cold.search({"A","D",day}, TrainSortMode::DepartureTime, direct).ok());
        const auto directUs = timer.nsecsElapsed() / 1000;
        QVERIFY(!direct.isEmpty());
        auto q=transferFixture::query("A","Z");
        timer.restart();
        q.budget.maxExpandedStates=300;
        TransferSearchResults results;
        QVERIFY(cold.searchTransfers(q,results).ok());
        QCOMPARE(results.completion,SearchCompletion::TRUNCATED);
        QVERIFY(results.expandedStates<=300);
        auto search=timer.restart();
        StatisticsSnapshot snap;
        StatisticsResult report;
        QVERIFY(cold.statisticsSnapshot(snap).ok());
        QVERIFY(StatisticsService::calculate(snap,{},report).ok());
        QCOMPARE(report.passengers.orders,80);
        QCOMPARE(report.waits.waiting,50);
        auto stats=timer.restart();
        OrdersDialog dialog(cold);
        dialog.show();QCoreApplication::processEvents();
        QCOMPARE(dialog.findChild<QTableWidget *>("orderResults")->rowCount(),80);
        auto display=timer.elapsed();
        qInfo()<<"PROFILE trains=180 orders=80 waiting=50 expanded="<<results.expandedStates
               <<"ms load seed recover search stats ordersUI"<<load<<seed<<restore<<search<<stats<<display;
        qInfo()<<"PROFILE us direct seatPlan staticSave queueRestore"
               <<directUs<<seatsUs<<saveUs<<queueUs<<"CPU"<<QSysInfo::currentCpuArchitecture();
    }
    void repeat() {
        QTemporaryDir base;
        ApplicationController live(base.path(),clockNow);
        live.initialize();
        QList<qint64> rss;
        qint64 longest=0;
        for (int i=0;i<12;++i) {
            QElapsedTimer timer;
            timer.start();
            QString path;
            {
                auto app=ApplicationController::statisticsDemo(false);
                path=app.dataDirectory();
                QVERIFY(app.trainStatus().ok());
                MainWindow win(app);
                win.resize(1200,760);win.show();
                auto *toggle=win.findChild<QPushButton *>("activity");
                for (int j=0;j<4;++j) {
                    toggle->click();
                    QCoreApplication::processEvents();
                }
                for (int j=0;j<2;++j) {
                    TrainManagementPage page(app);
                    page.show();QCoreApplication::processEvents();
                    QCOMPARE(page.findChild<QTableWidget *>("plans")->rowCount(),int(app.trainCount()));
                    page.close();
                }
            }
            QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
            QVERIFY(!QFileInfo::exists(path));
            QVERIFY(!QFileInfo::exists(base.filePath("trains.json")));
            QVERIFY(!QFileInfo::exists(base.filePath("state.json")));
            longest=qMax(longest,timer.elapsed());
            rss<<resident();
        }
        qInfo()<<"PROFILE demos=12 toggles=48 dialogs=24 longestCycleMs"<<longest<<"residentKiB"<<rss;
#ifdef Q_OS_MACOS
        struct rusage use{};
        if (!getrusage(RUSAGE_SELF,&use)) qInfo()<<"PROFILE peakKiB"<<use.ru_maxrss/1024;
#endif
    }
};
QTEST_MAIN(CourseWorkload)
#include "test_courseworkload.moc"
