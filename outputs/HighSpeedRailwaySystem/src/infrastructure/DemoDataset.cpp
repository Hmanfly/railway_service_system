// 将已标注的演示资源复制到全新临时目录。后续购票走正式的读写和恢复协议。
#include "DemoDataset.h"
#include "infrastructure/JsonDataStore.h"
#include "JsonFile.h"
#include <QDir>
#include <QFile>
#include <QResource>

static void installDemoResources()
{
    Q_INIT_RESOURCE(course);
}

namespace rail::demo {
static void ensureResources()
{
    static const bool registered = (installDemoResources(), true);
    Q_UNUSED(registered)
}

ServiceResult readTemplates(QVector<Train> &runs)
{
    ensureResources();
    return JsonDataStore::readPlans(":/demo/trains.json", runs);
}

ServiceResult install(const QString &directory)
{
    ensureResources();
    for (const QString name : {"trains.json", "demo-orders.json"}) {
        QFile source(":/demo/" + name);
        if (!source.open(QIODevice::ReadOnly))
            return {ServiceResult::Code::ReadError, "无法读取课程设计测试数据"};
        const auto destination = name == "trains.json" ? name : QString("state.json");
        QSaveFile target(QDir(directory).filePath(destination));
        if (auto result = json::commit(target, source.readAll()); !result.ok())
            return result;
    }
    return {ServiceResult::Code::Success, {}};
}
} // namespace rail::demo
