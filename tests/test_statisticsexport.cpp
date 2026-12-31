// 独立统计用例，使用临时目录或值快照。
#include "StatisticsFixtures.h"
#include "infrastructure/StatisticsCsv.h"
using namespace sf;
class ExportTest:public QObject {
    Q_OBJECT
private slots:
    void reports_data() {
        QTest::addColumn<int>("kind");
        for (int i=0;i<5;++i) QTest::addRow("%d",i)<<i;
    }
    void reports() {
        QFETCH(int,kind);
        Session a;
        auto o=buy(a.app,path(1,"a",1));
        StatisticsResult r;
        QVERIFY(StatisticsService::calculate(a.capture(),{},r).ok());
        QVERIFY(StatisticsCsv::save(r,Report(kind),a.dir.filePath("示例.csv")).ok());
        auto bytes=fixture::read(a.dir,"示例.csv");
        QVERIFY(bytes.startsWith(QByteArray::fromHex("efbbbf")));
        QVERIFY(!bytes.contains(o.phoneNumber.toUtf8()) && !bytes.contains(o.passengerNames.first().toUtf8()));
        QVERIFY(bytes.contains("revision,1") && bytes.contains("UTC+8"));
        if (kind<2) QVERIFY(bytes.contains("10000"));
        QCOMPARE(bytes,StatisticsCsv::encode(r,Report(kind)));
    }
    void protection() {
        StatisticsResult r;
        stats::TrainUse row;
        row.runID=" \t=1+2";
        row.number="中,\"文\n站";
        r.inventory.runs.append(row);
        auto bytes=StatisticsCsv::encode(r,Report::Trains);
        QVERIFY(bytes.contains("\"' \t=1+2\""));
        QVERIFY(bytes.contains("\"中,\"\"文\n站\""));
    }
    void failures() {
        Session a;
        StatisticsResult r;
        QVERIFY(StatisticsService::calculate(a.capture(),{},r).ok());
        QVERIFY(!StatisticsCsv::save(r,Report::Trend,a.dir.filePath("missing/test.csv")).ok());
        QVERIFY(!StatisticsCsv::save(r,Report::Trend,a.dir.filePath("state.json")).ok());
        QVERIFY(StatisticsCsv::encode(r,Report::Trend).contains("交易组起日"));
    }
};
QTEST_GUILESS_MAIN(ExportTest)
#include "test_statisticsexport.moc"
