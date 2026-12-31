// 用临时目录和 Qt 事件循环检查启动、重新加载、实际查询及偏好恢复，隔离正式文件。
#include "JsonFixtures.h"
#include "infrastructure/ApplicationController.h"
#include "ui/MainWindow.h"
#include "ui/Theme.h"
#include "ui/dialogs/TrainSearchDialog.h"
#include "ui/dialogs/SeatInventoryDialog.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDateEdit>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QScopeGuard>
#include <QSpinBox>
#include <QTableWidget>
#include <QTest>
#include <QTimer>

using namespace rail;
using namespace rail::ui;

namespace {

// 可选的离屏人工复核。只有明确指定截图目录时才保留独立的临时截图目录。
bool capture(QWidget &widget, const QString &name)
{
    const auto path = qEnvironmentVariable("RAIL_CAPTURE_DIR");
    if (path.isEmpty())
        return true;
    QTemporaryDir dir(QDir(path).filePath("desktop-XXXXXX"));
    if (!dir.isValid())
        return false;
    dir.setAutoRemove(false);
    return widget.grab().save(dir.filePath(name + ".png"));
}

} // namespace

class DesktopTest : public QObject {
    Q_OBJECT

private slots:
    void initTestCase()
    {
        qApp->setApplicationVersion(RAIL_VERSION);
        theme::install(*qApp);
    }

    void firstRunAndReload()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        ApplicationController app(dir.path());
        app.initialize();
        MainWindow window(app);
        window.show();
        auto *entry = window.findChild<QPushButton *>("searchEntry");
        auto *status = window.findChild<QLabel *>("dataStatus");
        QVERIFY(status && entry && !entry->isEnabled());
        QVERIFY(status->text().contains("未找到 trains.json"));
        QVERIFY(QDir(dir.path()).entryList(QDir::Files).isEmpty());
        for (const auto size : {QSize(1440, 900), QSize(1200, 760)}) {
            window.resize(size);
            QApplication::processEvents();
            QCOMPARE(window.size(), size);
            QVERIFY(status->width() >= status->minimumSizeHint().width());
            QVERIFY(capture(window, "home-" + QString::number(size.width())));
        }
        QVERIFY(fixture::write(dir, "trains.json", fixture::trains({fixture::train()})));
        QTimer::singleShot(0, &window, [&] {
            auto *dialog = window.findChild<QDialog *>("informationDialog");
            QVERIFY(dialog);
            const auto close = qScopeGuard([dialog] { dialog->reject(); });
            auto *reload = dialog->findChild<QPushButton *>("reloadTrains");
            QVERIFY(reload);
            QTest::mouseClick(reload, Qt::LeftButton);
            QApplication::processEvents();
            for (auto *label : dialog->findChildren<QLabel *>()) {
                if (label->wordWrap())
                    QVERIFY(label->height() >= label->heightForWidth(label->width()));
            }
            QVERIFY(capture(*dialog, "information"));
        });
        window.findChild<QPushButton *>("informationButton")->click();
        QVERIFY(entry->isEnabled());
        QVERIFY(status->text().contains("已加载 1"));
        QVERIFY(!window.findChild<QPushButton *>("seatEntry")->isEnabled());
    }

    void errorStatusAndIsolation()
    {
        QTemporaryDir dir;
        QVERIFY(fixture::write(dir, "trains.json", "[]"));
        QVERIFY(fixture::write(dir, "settings.json", "{"));
        ApplicationController app(dir.path());
        app.initialize();
        MainWindow window(app);
        window.resize(1200, 760);
        window.show();
        const auto *status = window.findChild<QLabel *>("dataStatus");
        QVERIFY(status->text().contains("车次加载失败"));
        QVERIFY(status->text().contains("设置异常"));
        QVERIFY(status->toolTip().contains("根节点"));
        QVERIFY(!window.findChild<QPushButton *>("searchEntry")->isEnabled());
        QCOMPARE(fixture::read(dir, "trains.json"), QByteArray("[]"));
        QCOMPARE(fixture::read(dir, "settings.json"), QByteArray("{"));
    }

    void searchFromSidebar()
    {
        QTemporaryDir dir;
        QVERIFY(fixture::write(dir, "trains.json", fixture::trains({fixture::train()})));
        ApplicationController app(dir.path());
        app.initialize();
        MainWindow window(app);
        window.show();
        bool queried = false;
        QTimer::singleShot(0, &window, [&] {
            auto *dialog = window.findChild<TrainSearchDialog *>();
            QVERIFY(dialog);
            const auto close = qScopeGuard([dialog] { dialog->reject(); });
            auto *table = dialog->findChild<QTableWidget *>("directResults");
            auto *submit = dialog->findChild<QPushButton *>("searchButton");
            auto *from = dialog->findChild<QComboBox *>("startStation");
            auto *date = dialog->findChild<QDateEdit *>("serviceDate");
            auto *seat = dialog->findChild<QComboBox *>("seatClass");
            QVERIFY(table && submit && from && date && seat);
            auto *header = table->horizontalHeader();
            QVERIFY(header->viewport()->height() >= header->fontMetrics().height());
            QCOMPARE(table->rowCount(), 1);
            QCOMPARE(table->item(0, 0)->text(), QString("G101"));
            QCOMPARE(table->item(0, 3)->text(), QString("2026-12-21 00:40"));
            QCOMPARE(table->item(0, 4)->text(), QString("70 分钟"));
            QCOMPARE(table->item(0, 5)->text(), QString("¥30.00"));
            QVERIFY(capture(*dialog, "search"));
            from->setCurrentText("乙站");
            QCOMPARE(table->rowCount(), 0);
            QTest::mouseClick(submit, Qt::LeftButton);
            QCOMPARE(table->rowCount(), 0);
            date->setDate(QDate(2026, 12, 21));
            seat->setCurrentIndex(1);
            QTest::mouseClick(submit, Qt::LeftButton);
            QCOMPARE(table->rowCount(), 1);
            QCOMPARE(table->item(0, 5)->text(), QString("¥25.00"));
            from->setCurrentText("丙站");
            QTest::mouseClick(submit, Qt::LeftButton);
            QCOMPARE(table->rowCount(), 0);
            QVERIFY(dialog->findChild<QLabel *>("searchSummary")->text().contains("不能相同"));
            queried = true;
        });
        window.findChild<QPushButton *>("searchEntry")->click();
        QVERIFY(queried);
    }

    void stateFileWarning()
    {
        QTemporaryDir dir;
        QVERIFY(fixture::write(dir, "trains.json", fixture::trains({fixture::train()})));
        QVERIFY(fixture::write(dir, "state.json", "{ }"));
        ApplicationController controller(dir.path());
        controller.initialize();
        MainWindow window(controller);
        QVERIFY(!window.findChild<QPushButton *>("searchEntry")->isEnabled());
        auto *label = window.findChild<QLabel *>("dataStatus");
        QVERIFY(label->text().contains("库存尚未恢复"));
        QVERIFY(label->toolTip().contains("state.json"));
    }

    void demoFromHomeIsIsolated()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        ApplicationController controller(dir.path());
        controller.initialize();
        MainWindow window(controller);
        window.show();
        auto *button = window.findChild<QPushButton *>("demoEntry");
        QVERIFY(button && button->isEnabled());
        bool opened = false;
        QTimer::singleShot(0, &window, [&] {
            auto *dialog = window.findChild<TrainSearchDialog *>();
            QVERIFY(dialog);
            const auto close = qScopeGuard([dialog] { dialog->reject(); });
            QVERIFY(dialog->windowTitle().contains("课程设计测试数据"));
            auto *table = dialog->findChild<QTableWidget *>("directResults");
            auto *people = dialog->findChild<QSpinBox *>("passengerCount");
            auto *full = dialog->findChild<QCheckBox *>("fullTimetable");
            auto *sort = dialog->findChild<QComboBox *>("sortMode");
            auto *submit = dialog->findChild<QPushButton *>("searchButton");
            QVERIFY(people && full && table && sort && submit);
            QCOMPARE(table->rowCount(), 2);
            people->setValue(9);
            submit->click();
            QCOMPARE(table->rowCount(), 0);
            QVERIFY(dialog->findChild<QLabel *>("searchSummary")->text().contains("余票"));
            people->setValue(1);
            full->click();
            sort->setCurrentIndex(sort->findData(int(TrainSortMode::Availability)));
            QCOMPARE(table->rowCount(), 3);
            QCOMPARE(table->item(0, 6)->text(), "8 张");
            QCOMPARE(table->item(1, 6)->text(), "5 张");
            QVERIFY(table->item(2, 6)->text().contains("售罄"));
            table->selectRow(1);
            QApplication::processEvents();
            QVERIFY(capture(*dialog, "demo-search"));
            opened = true;
        });
        button->click();
        QVERIFY(opened);
        QCOMPARE(controller.trainCount(), 0u);
        QVERIFY(!window.findChild<QPushButton *>("searchEntry")->isEnabled());
        QVERIFY(QDir(dir.path()).entryList(QDir::Files).isEmpty());
    }

    void intervalMatrixInteraction()
    {
        auto controller = ApplicationController::courseDemo();
        TrainSearchDialog search(controller);
        search.show();
        auto *results = search.findChild<QTableWidget *>("directResults");
        QCOMPARE(results->rowCount(), 2);
        results->selectRow(1);
        QCOMPARE(results->item(1, 0)->text(), "G701");
        bool inspected = false;
        QTimer::singleShot(0, &search, [&] {
            auto *dialog = search.findChild<SeatInventoryDialog *>();
            QVERIFY(dialog);
            const auto close = qScopeGuard([dialog] { dialog->reject(); });
            auto *table = dialog->findChild<QTableWidget *>("inventoryMatrix");
            auto *from = dialog->findChild<QComboBox *>("inventoryFrom");
            auto *to = dialog->findChild<QComboBox *>("inventoryTo");
            auto *seat = dialog->findChild<QComboBox *>("inventoryClass");
            auto *count = dialog->findChild<QLabel *>("inventoryCount");
            QVERIFY(table && from && to && seat && count);
            QCOMPARE(table->rowCount(), 10);
            QCOMPARE(table->columnCount(), 7);
            QCOMPARE(table->editTriggers(), QAbstractItemView::NoEditTriggers);
            QCOMPARE(table->item(0, 3)->text(), "占用 01");
            QCOMPARE(table->item(0, 4)->text(), "占用 02");
            QCOMPARE(table->item(0, 6)->text(), "空闲");
            QVERIFY(count->text().contains("5 / 10"));
            QApplication::processEvents();
            QVERIFY(capture(*dialog, "inventory"));
            from->setCurrentIndex(3);
            QCOMPARE(to->count(), 1);
            QCOMPARE(table->item(0, 2)->text(), "可用");
            QVERIFY(count->text().contains("7 / 10"));
            QApplication::processEvents();
            QVERIFY(capture(*dialog, "last-interval"));
            from->setCurrentIndex(0);
            to->setCurrentIndex(0);
            QVERIFY(count->text().contains("8 / 10"));
            seat->setCurrentIndex(1);
            QVERIFY(count->text().contains("4 / 4"));
            seat->setCurrentIndex(2);
            QVERIFY(count->text().contains("3 / 3"));
            inspected = true;
        });
        search.findChild<QPushButton *>("showInventory")->click();
        QVERIFY(inspected);
        search.findChild<QPushButton *>("searchButton")->click();
        QCOMPARE(results->item(1, 6)->text(), "5 张");
    }

    void preferencesSurviveRestart()
    {
        QTemporaryDir dir;
        QVERIFY(fixture::write(dir, "settings.json", fixture::settings()));
        {
            ApplicationController app(dir.path());
            app.initialize();
            MainWindow window(app);
            window.show();
            QTimer::singleShot(0, &window, [&] {
                auto *dialog = window.findChild<SettingsDialog *>();
                QVERIFY(dialog);
                const auto close = qScopeGuard([dialog] {
                    if (dialog->isVisible())
                        dialog->reject();
                });
                auto *limit = dialog->findChild<QSpinBox *>("maxSearchResults");
                QCOMPARE(limit->value(), 12);
                limit->setValue(4);
                dialog->findChild<QCheckBox *>("secondsOption")->setChecked(false);
                QVERIFY(capture(*dialog, "settings"));
                dialog->findChild<QPushButton *>("applySettings")->click();
            });
            window.findChild<QPushButton *>("settingsEntry")->click();
            QCOMPARE(app.settings().maxSearchResults, 4);
        }
        ApplicationController restart(dir.path());
        restart.initialize();
        MainWindow window(restart);
        QCOMPARE(window.findChild<QLabel *>("localTime")->text().size(), 5);
        QCOMPARE(restart.settings().maxSearchResults, 4);
        QCOMPARE(restart.settings().maxTransfers, 2);
        QVERIFY(!restart.settings().animationEnabled);
        QVERIFY(!QFile::exists(dir.filePath("trains.json")));
    }
};

QTEST_MAIN(DesktopTest)
#include "test_desktop.moc"
