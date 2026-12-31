// 后台统计、切换筛选与窗口布局，全部基于临时业务目录。
#include "StatisticsFixtures.h"
#include "ui/pages/StatisticsPage.h"
#include "ui/Theme.h"
#include "ui/MainWindow.h"
#include "infrastructure/StatisticsCsv.h"
#include <QListWidget>
#include "ui/pages/DashboardPage.h"
#include <QtTest>
#include <QComboBox>
#include <QLabel>
#include <QPushButton>
#include <QTabWidget>
#include <QDateEdit>
using namespace sf;
using namespace rail::ui;
class StatisticsUi : public QObject {
    Q_OBJECT
    static bool ready(QWidget &page){return page.findChild<QPushButton *>("exportStats")->isEnabled();}
private slots:
    void initTestCase(){qApp->setApplicationVersion(RAIL_VERSION); theme::install(*qApp);}
    void analyticsDemo() {
        auto app=ApplicationController::statisticsDemo(false);
        QVERIFY2(app.trainStatus().ok(),qPrintable(app.trainStatus().message));
        StatisticsSnapshot snapshot;
        QVERIFY(app.statisticsSnapshot(snapshot).ok());
        StatisticsResult result;
        auto status=StatisticsService::calculate(snapshot,{},result);
        QVERIFY2(status.ok(),qPrintable(status.message));
        QVERIFY(result.demo);
        QCOMPARE(result.waits.fulfilled,1);
        QCOMPARE(result.waits.cancelled,1);
        QCOMPARE(result.waits.expired,1);
        QCOMPARE(result.waits.waiting,1);
        QCOMPARE(*result.waits.meanMinutes,25.);
        QCOMPARE(result.finance.changes.repeated,1);
        QCOMPARE(result.finance.trends.size(),4);
        QVERIFY(result.finance.balanced);
        QVERIFY(result.finance.net);
        qInfo() << "DEMO FINANCE cents sales payments differences refunds net"
                << result.finance.sales << result.finance.payments
                << result.finance.differences << result.finance.refunds << *result.finance.net
                << "inventory" << result.inventory.occupied << result.inventory.cells
                << "wait" << result.waits.fulfilled << result.waits.waiting;
        QVERIFY(result.passengers.current.counts[2]);
        StatisticsPage page(app);
        page.show();
        QTRY_VERIFY(ready(page));
        page.findChild<QComboBox *>("range")->setCurrentIndex(1);
        QTRY_VERIFY(ready(page));
        QVERIFY(page.findChild<QLabel *>("computedAt")->text().contains("2026-12-20"));
    }
    void captureAndDrill() {
        auto app=ApplicationController::statisticsDemo(false);
        MainWindow home(app);
        home.show();
        const auto parent=qEnvironmentVariable("RAIL_CAPTURE_DIR");
        QTemporaryDir temp(parent.isEmpty()?QDir::tempPath()+"/stats-XXXXXX":parent+"/stats-XXXXXX");
        QVERIFY(temp.isValid());
        if (!parent.isEmpty()) temp.setAutoRemove(false);
        QTest::qWait(55);
        QVERIFY(home.grab().save(temp.filePath("StatsHome.png")));
        StatisticsPage p(app);
        p.resize(1440,900); p.show();
        QTRY_VERIFY(ready(p));
        auto *tabs=p.findChild<QTabWidget *>("analysisTabs");
        QVERIFY(!p.findChild<QVariantAnimation *>("chartFade"));
        const QStringList names={"StatsFinance","StatsHeat","StatsRanking","StatsWait","StatsTrips"};
        for (int i=0;i<names.size();++i) {
            tabs->setCurrentIndex(i);
            QTest::qWait(45);
            QVERIFY(p.grab().save(temp.filePath(names[i]+".png")));
            if (!i) QVERIFY(p.findChild<QWidget *>("waterfall")->grab().save(temp.filePath("StatsWaterfall.png")));
        }
        for (int i:{3,4}) {
            tabs->setCurrentIndex(i);
            QCoreApplication::processEvents();
            auto *chart=p.findChild<QWidget *>(i==3?"waits":"trips");
            chart->grab();
            int rows=-1;
            QTimer::singleShot(0,&p,[&]{
                if (auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget())) {
                    if (auto *list=dialog->findChild<QListWidget *>("recordIDs")) rows=list->count();
                    dialog->reject();
                }
            });
            QTest::mouseClick(chart,Qt::LeftButton,{},i==3?QPoint(chart->width()*3/4,chart->height()/2-40):QPoint(50,80));
            QVERIFY(rows>0);
        }
        StatisticsSnapshot snapshot;
        QVERIFY(app.statisticsSnapshot(snapshot).ok());
        StatisticsResult r;
        QVERIFY(StatisticsService::calculate(snapshot,{},r).ok());
        for (int i=0;i<5;++i)
            QVERIFY(StatisticsCsv::save(r,Report(i),temp.filePath(StatisticsCsv::names().at(i)+".csv")).ok());
    }
    void overview() {
        Session a;
        MainWindow win(a.app);
        auto *page=win.findChild<DashboardPage *>();
        auto values=page->findChildren<QLabel *>("metricValue");
        QCOMPARE(values.size(),6);
        QVERIFY(page->findChild<QLabel *>("overview")->text().contains("暂无"));
        const auto o=buy(a.app,path(1,"book",2));
        page->refresh(a.app);
        QCOMPARE(values.at(2)->text(),QString("2"));
        QCOMPARE(values.last()->text(),QString("200.00"));
        a.now=a.now.addDays(1);
        release(a.app,o);
        page->refresh(a.app);
        QCOMPARE(values.last()->text(),QString("−200.00"));
        QCOMPARE(values.at(1)->text(),QString("0"));
        QVERIFY(win.findChild<QPushButton *>("chartEntry")->isEnabled());
    }
    void tabsAndSizes() {
        Session a;
        buy(a.app,path(2,"book",2));
        StatisticsPage p(a.app); p.show();
        QTRY_VERIFY(ready(p));
        auto *tabs=p.findChild<QTabWidget *>("analysisTabs");
        QVERIFY(tabs);
        for (auto size:{QSize(960,580),QSize(1200,760),QSize(1440,900)}) {
            p.resize(size);
            for (int i=0;i<5;++i) {
                tabs->setCurrentIndex(i);
                QCoreApplication::processEvents();
                QCOMPARE(p.size(),size);
                QVERIFY(!p.grab().isNull());
            }
        }
        p.findChild<QComboBox *>("rankBy")->setCurrentIndex(2);
        for (QString name:{"trend","waterfall","heatmap","rank","waits","trips"}) QVERIFY(p.findChild<QWidget *>(name));
    }
    void latestFilter() {
        Session a;
        StatisticsPage p(a.app); p.show();
        auto *range=p.findChild<QComboBox *>("range");
        for (int i=1;i<6;++i) range->setCurrentIndex(i);
        p.findChild<QComboBox *>("run")->setCurrentIndex(1);
        p.findChild<QComboBox *>("seatClass")->setCurrentIndex(1);
        p.findChild<QComboBox *>("group")->setCurrentIndex(2);
        QTRY_VERIFY(ready(p));
        QCOMPARE(p.findChild<QComboBox *>("heatRun")->count(),1);
        auto *note=p.findChild<QLabel *>("computedAt");
        QVERIFY(note->text().contains("暂无"));
        p.findChild<QDateEdit *>("endDate")->setDate(a.now.date().addDays(-2));
        QTRY_VERIFY(note->text().contains("无效"));
        QVERIFY(!ready(p));
    }
    void autoRefresh() {
        Session a;
        StatisticsPage p(a.app); p.show();
        QTRY_VERIFY(ready(p));
        buy(a.app,path(1,"book",1));
        QTRY_VERIFY(p.findChild<QLabel *>("computedAt")->text().contains(QString("修订 %1 ").arg(a.app.revision())));
        p.findChild<QPushButton *>("refreshStats")->click();
        QTRY_VERIFY(ready(p));
    }
    void notInitialized() {
        QTemporaryDir d;
        ApplicationController app(d.path());
        StatisticsPage p(app);
        QVERIFY(!ready(p));
        QVERIFY(p.findChild<QLabel *>("computedAt")->text().contains("数据未就绪"));
    }
};
QTEST_MAIN(StatisticsUi)
#include "test_statisticsui.moc"
