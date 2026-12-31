// 在真实 Qt 事件循环中验证窗口布局、禁用入口、键盘、动效及会话偏好。
#include "ui/MainWindow.h"
#include "ui/Theme.h"
#include "ui/widgets/Sidebar.h"

#include <QApplication>
#include <QCheckBox>
#include <QDir>
#include <QLabel>
#include <QPushButton>
#include <QStackedWidget>
#include <QTest>
#include <QTimer>

using namespace rail::ui;

namespace {

// 默认不写截图。仅在指定已存在的输出目录时，保存该次运行的真实窗口。
bool capture(QWidget &widget, const QString &name)
{
    const auto directory = qEnvironmentVariable("RAIL_CAPTURE_DIR");
    return directory.isEmpty() || widget.grab().save(QDir(directory).filePath(name + ".png"));
}

} // namespace

class WindowTest : public QObject {
    Q_OBJECT

private slots:
    void initTestCase()
    {
        qApp->setApplicationVersion(RAIL_VERSION);
        theme::install(*qApp);
    }

    void layoutAndEmptyState()
    {
        MainWindow window;
        QCOMPARE(window.size(), QSize(1440, 900));
        QCOMPARE(window.minimumSize(), QSize(1200, 760));
        window.show();
        QTRY_VERIFY(window.isVisible());
        QCOMPARE(window.findChild<QStackedWidget *>()->count(), 1);
        for (const auto size : {QSize(1440, 900), QSize(1200, 760)}) {
            window.resize(size);
            QApplication::processEvents();
            QCOMPARE(window.size(), size);
            int cards = 0;
            int unavailableValues = 0;
            for (auto *frame : window.findChildren<QFrame *>()) {
                if (frame->property("role") == "card")
                    ++cards;
                if (frame->property("role") == "value") {
                    auto *value = qobject_cast<QLabel *>(frame);
                    QVERIFY(value);
                    QCOMPARE(value->text(), QString("—"));
                    ++unavailableValues;
                }
            }
            QCOMPARE(cards, 6);
            QCOMPARE(unavailableValues, 6);
            for (auto *label : window.findChildren<QLabel *>()) {
                if (label->isVisible() && !label->text().isEmpty()) {
                    QVERIFY2(label->width() >= label->minimumSizeHint().width(),
                             qPrintable(label->text()));
                    QVERIFY2(window.rect().contains(label->mapTo(&window, label->rect().center())),
                             qPrintable(label->text()));
                }
            }
            QVERIFY(capture(window, QString("window-%1").arg(size.width())));
        }
    }

    void clockAdvances()
    {
        MainWindow window;
        auto *time = window.findChild<QLabel *>("localTime");
        auto *date = window.findChild<QLabel *>("localDate");
        QVERIFY(time && date);
        const auto initial = time->text();
        QVERIFY(QTime::fromString(initial, "HH:mm:ss").isValid());
        QVERIFY(!date->text().isEmpty());
        QTRY_VERIFY_WITH_TIMEOUT(time->text() != initial, 3000);
    }

    void businessActionsStayDisabled()
    {
        MainWindow window;
        for (const QString item : {"search", "transfer", "orders", "wait", "seat",
                                   "chart", "train", "log"}) {
            auto *entry = window.findChild<QPushButton *>(item + "Entry");
            QVERIFY(entry && !entry->isEnabled());
            QVERIFY(entry->toolTip().contains("尚未开放"));
        }
    }

    void sidebarKeyboardAndAnimation()
    {
        MainWindow window;
        window.show();
        auto *sidebar = window.findChild<Sidebar *>();
        auto *toggle = window.findChild<QPushButton *>("toggleSidebar");
        QVERIFY(sidebar && toggle);
        toggle->setFocus();
        QTest::keyClick(toggle, Qt::Key_Space);
        QTRY_COMPARE(sidebar->width(), tokens::compactWidth);
        QVERIFY(capture(window, "compact"));
        QTest::keyClick(toggle, Qt::Key_Space);
        QTRY_COMPARE(sidebar->width(), tokens::sidebarWidth);
        QTest::keyClick(toggle, Qt::Key_Tab);
        QTRY_VERIFY(window.findChild<QPushButton *>("informationButton")->hasFocus());
    }

    void sessionSettings()
    {
        MainWindow window;
        window.show();
        auto *clock = window.findChild<QLabel *>("localTime");
        auto *settings = window.findChild<QPushButton *>("settingsEntry");
        auto *toggle = window.findChild<QPushButton *>("toggleSidebar");
        QVERIFY(clock && settings && toggle);
        QCOMPARE(clock->text().size(), 8);
        // 在模态事件循环里真实操作复选框和取消/应用按钮。
        for (bool apply : {false, true}) {
            bool interacted = false;
            QTimer::singleShot(0, &window, [&] {
                auto *dialog = window.findChild<SettingsDialog *>();
                QVERIFY(dialog);
                auto *seconds = dialog->findChild<QCheckBox *>("secondsOption");
                auto *animation = dialog->findChild<QCheckBox *>("animationOption");
                auto *confirm = dialog->findChild<QPushButton *>("applySettings");
                if (!seconds || !animation || !confirm) {
                    dialog->reject();
                    QFAIL("设置控件缺失");
                }
                interacted = capture(*dialog, "settings") && seconds->isChecked()
                             && animation->isChecked();
                QTest::keyClick(seconds, Qt::Key_Space);
                QTest::keyClick(animation, Qt::Key_Space);
                if (apply)
                    QTest::mouseClick(confirm, Qt::LeftButton);
                else
                    QTest::keyClick(dialog, Qt::Key_Escape);
            });
            QTest::mouseClick(settings, Qt::LeftButton);
            QVERIFY(interacted);
            QCOMPARE(clock->text().size(), apply ? 5 : 8);
        }
        QTest::mouseClick(toggle, Qt::LeftButton);
        QCOMPARE(window.findChild<Sidebar *>()->width(), tokens::compactWidth);
    }

    void informationUsesRuntimeVersion()
    {
        MainWindow window;
        window.show();
        bool found = false;
        QTimer::singleShot(0, &window, [&] {
            auto *dialog = window.findChild<QDialog *>("informationDialog");
            QVERIFY(dialog);
            for (auto *label : dialog->findChildren<QLabel *>())
                found |= label->text() == qVersion();
            found &= capture(*dialog, "information");
            QTest::keyClick(dialog, Qt::Key_Escape);
        });
        QTest::mouseClick(window.findChild<QPushButton *>("informationButton"), Qt::LeftButton);
        QVERIFY(found);
    }
};

QTEST_MAIN(WindowTest)
#include "test_window.moc"
