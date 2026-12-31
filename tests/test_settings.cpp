// 通过临时目录验证配置默认值、按字段校验、重启恢复和原子写入保护。
#include "JsonFixtures.h"
#include "infrastructure/JsonDataStore.h"
#include "JsonFile.h"

#include <QTest>

using namespace rail;
using Code = ServiceResult::Code;

namespace {

// 在真实 QSaveFile 临时文件中只写一半，稳定复现磁盘短写，无需修改系统权限。
class ShortWriteFile final : public QSaveFile {
public:
    using QSaveFile::QSaveFile;

protected:
    qint64 writeData(const char *bytes, qint64 size) override
    {
        return QSaveFile::writeData(bytes, size / 2);
    }
};

} // namespace

class SettingsTest : public QObject {
    Q_OBJECT

private slots:
    void missingUsesDefaultsWithoutWriting()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        SystemSettings settings;
        settings.maxTransfers = 9;
        const auto result = JsonDataStore(dir.path()).loadSettings(settings);
        QVERIFY(result.ok());
        QVERIFY(!result.message.isEmpty());
        QCOMPARE(settings.maxTransfers, 3);
        QCOMPARE(settings.minTransferMinutes, 15);
        QCOMPARE(settings.maxWaitMinutes, 120);
        QCOMPARE(settings.departureCutoffMinutes, 30);
        QCOMPARE(settings.maxSearchResults, 20);
        QVERIFY(settings.animationEnabled && settings.showSeconds);
        QCOMPARE(settings.theme, QString("dark"));
        QVERIFY(!QFile::exists(dir.filePath("settings.json")));
    }

    void readIndependentVersionOne()
    {
        QTemporaryDir dir;
        QVERIFY(fixture::write(dir, "settings.json", fixture::settings()));
        SystemSettings settings;
        QVERIFY(JsonDataStore(dir.path()).loadSettings(settings).ok());
        QCOMPARE(settings.maxTransfers, 2);
        QCOMPARE(settings.maxSearchResults, 12);
        QVERIFY(!settings.animationEnabled && settings.showSeconds);
    }

    void saveAndReopen()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const SystemSettings original{0, 8, 180, 15, 30, false, "dark", false};
        QVERIFY(JsonDataStore(dir.path()).saveSettings(original).ok());
        const auto json = QJsonDocument::fromJson(fixture::read(dir, "settings.json")).object();
        QCOMPARE(json.value("schemaVersion").toInt(), 1);
        QCOMPARE(json.value("maxWaitMinutes").toInt(), 180);
        SystemSettings restored;
        QVERIFY(JsonDataStore(dir.path()).loadSettings(restored).ok());
        QCOMPARE(restored.maxTransfers, 0);
        QCOMPARE(restored.minTransferMinutes, 8);
        QCOMPARE(restored.maxWaitMinutes, 180);
        QCOMPARE(restored.departureCutoffMinutes, 15);
        QCOMPARE(restored.maxSearchResults, 30);
        QVERIFY(!restored.animationEnabled && !restored.showSeconds);
        QCOMPARE(restored.theme, original.theme);
    }

    void invalidFields_data()
    {
        QTest::addColumn<QString>("key");
        QTest::addColumn<QJsonValue>("value");
        QTest::newRow("missing") << QString("maxTransfers") << QJsonValue(QJsonValue::Undefined);
        QTest::newRow("negative") << QString("minTransferMinutes") << QJsonValue(-1);
        QTest::newRow("zero-wait") << QString("maxWaitMinutes") << QJsonValue(0);
        QTest::newRow("fraction") << QString("departureCutoffMinutes") << QJsonValue(1.5);
        QTest::newRow("zero-limit") << QString("maxSearchResults") << QJsonValue(0);
        QTest::newRow("string-bool") << QString("animationEnabled") << QJsonValue("false");
        QTest::newRow("seconds-type") << QString("showSeconds") << QJsonValue(1);
        QTest::newRow("unknown-theme") << QString("theme") << QJsonValue("unknown");
        QTest::newRow("future-version") << QString("schemaVersion") << QJsonValue(2);
        QTest::newRow("unexpected") << QString("futureOption") << QJsonValue(true);
    }

    void invalidFields()
    {
        QFETCH(QString, key);
        QFETCH(QJsonValue, value);
        QTemporaryDir dir;
        auto root = QJsonDocument::fromJson(fixture::settings()).object();
        root.insert(key, value);
        const auto bytes = QJsonDocument(root).toJson();
        QVERIFY(fixture::write(dir, "settings.json", bytes));
        JsonDataStore store(dir.path());
        SystemSettings settings;
        settings.maxWaitMinutes = 77;
        const auto result = store.loadSettings(settings);
        QVERIFY(!result.ok());
        QVERIFY2(result.message.contains(key), qPrintable(result.message));
        QCOMPARE(settings.maxWaitMinutes, 77);
        QVERIFY(!store.saveSettings(SystemSettings{}).ok());
        QCOMPARE(fixture::read(dir, "settings.json"), bytes);
    }

    void rejectedUpdateLeavesBothFilesAlone()
    {
        QTemporaryDir dir;
        QVERIFY(fixture::write(dir, "settings.json", fixture::settings()));
        const auto trains = fixture::trains({fixture::train()});
        QVERIFY(fixture::write(dir, "trains.json", trains));
        JsonDataStore store(dir.path());
        SystemSettings invalid;
        invalid.maxTransfers = -1;
        QCOMPARE(store.saveSettings(invalid).code, Code::InvalidData);
        QCOMPARE(fixture::read(dir, "settings.json"), fixture::settings());
        QVERIFY(store.saveSettings(SystemSettings{}).ok());
        QCOMPARE(fixture::read(dir, "backup/settings.json"), fixture::settings());
        QCOMPARE(fixture::read(dir, "trains.json"), trains);
    }

    void atomicShortWriteKeepsOriginal()
    {
        QTemporaryDir dir;
        const auto original = fixture::trains({fixture::train()});
        QVERIFY(fixture::write(dir, "trains.json", original));
        {
            ShortWriteFile file(dir.filePath("trains.json"));
            const auto result = json::commit(file, fixture::trains({}));
            QCOMPARE(result.code, Code::WriteError);
            QVERIFY(result.message.contains("写入不完整"));
        }
        QCOMPARE(fixture::read(dir, "trains.json"), original);
        QCOMPARE(QDir(dir.path()).entryList(QDir::Files | QDir::Hidden).size(), 1);
    }
};

QTEST_APPLESS_MAIN(SettingsTest)
#include "test_settings.moc"
