// 桌面入口选择数据目录并组装依赖。控制器的生命周期覆盖主窗口及其对话框。
#include "infrastructure/ApplicationController.h"
#include "ui/PassengerWindow.h"
#include "ui/Theme.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QStandardPaths>
#include <QSettings>
#include <QMessageBox>

namespace {

QString defaultDataDirectory()
{
    QDir base(QCoreApplication::applicationDirPath());
#ifdef Q_OS_MACOS
    // macOS 可执行文件位于 .app/Contents/MacOS，用户文件始终放在签名包外。
    if (base.dirName() == "MacOS") {
        base.cdUp();
        base.cdUp();
        base.cdUp();
    }
#endif
    // 分发包与工程并列，源码构建可从项目根目录或其 build 子目录启动。
    QDir project(base.filePath("HighSpeedRailwaySystem"));
    if (project.exists("TASKBOOK.md"))
        return project.filePath("data");
    QDir ancestor = base;
    do {
        if (ancestor.exists("TASKBOOK.md") && ancestor.exists("CMakeLists.txt"))
            return ancestor.filePath("data");
    } while (ancestor.cdUp());

    if (QDir::current().exists("TASKBOOK.md") && QDir::current().exists("CMakeLists.txt"))
        return QDir::current().filePath("data");
    return base.filePath("data");
}

} // namespace

int main(int argc, char *argv[])
{
    QApplication application(argc, argv);
    if (!QGuiApplication::primaryScreen()) {
        qCritical("无法访问桌面显示器，请在图形会话中启动 Aurora Rail。");
        return 1;
    }
    QApplication::setApplicationName("Aurora Rail");
    QApplication::setApplicationVersion(RAIL_VERSION);
    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOption({"data-dir", "指定本地数据目录", "directory"});
    parser.addOption({"practice-dir", "指定独立内置线路目录", "directory"});
    parser.process(application);
    rail::ui::theme::install(application);

    // 旧版有业务文件时优先打开原目录。只有专用练习目录才允许创建模拟班次。
    const QDir support(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
    const QDir legacy(defaultDataDirectory());
    const bool existing = legacy.exists("trains.json") || legacy.exists("state.json") ||
                          legacy.exists("backup/trains.json") || legacy.exists("backup/state.json");
    const auto local = existing || legacy.exists("settings.json") ? legacy.absolutePath() : support.filePath("Local");
    const auto practice = parser.isSet("practice-dir") ? QDir(parser.value("practice-dir")).absolutePath()
                                                      : support.filePath("Practice");
    QSettings preferences(support.filePath("workspace.ini"), QSettings::IniFormat);
    auto directory = preferences.value("lastDirectory", existing ? local : practice).toString();
    if (parser.isSet("practice-dir")) directory = practice;
    if (parser.isSet("data-dir")) directory = QDir(parser.value("data-dir")).absolutePath();
    bool usePractice = !parser.isSet("data-dir") && QDir(directory) == QDir(practice);
    bool remember = false;
    constexpr int switchWorkspace = 72;
    for (;;) {
        rail::ApplicationController controller(directory);
        if (usePractice) controller.initializePassengerSchedule();
        else controller.initialize();
        rail::ui::PassengerWindow window(controller, support.filePath("admin.json"), practice, local);
        if (remember && !parser.isSet("practice-dir") && !parser.isSet("data-dir")) {
            preferences.setValue("lastDirectory", directory);
            preferences.sync();
            if (preferences.status() != QSettings::NoError)
                QMessageBox::warning(&window, "工作区偏好", "未能保存目录选择，下次启动请重新选择。");
        }
        QObject::connect(&window, &rail::ui::PassengerWindow::workspaceRequested, &window,
                         [&](const QString &path) {
            directory = path;
            usePractice = QDir(path) == QDir(practice);
            remember = true;
            QCoreApplication::exit(switchWorkspace);
        });
        window.show();
        const int result = application.exec();
        if (result != switchWorkspace) return result;
        // 先析构旧窗口及调度器，下一次事件循环只持有新目录的控制器。
    }
}
