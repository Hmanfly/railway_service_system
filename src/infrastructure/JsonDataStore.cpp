// 设置文件的字段、范围和版本兼容规则。车次编解码在 TrainJson.cpp 中独立实现。
#include "infrastructure/JsonDataStore.h"

#include "JsonFile.h"

#include <QFileInfo>
#include <array>

namespace rail {
namespace {

using Code = ServiceResult::Code;

struct NumberSetting {
    const char *name;
    int SystemSettings::*member;
    int minimum;
};

// 字段名、读写成员和最小值共用一张表，避免加载与保存采用不同约束。
constexpr std::array<NumberSetting, 5> numbers{{
    {"maxTransfers", &SystemSettings::maxTransfers, 0},
    {"minTransferMinutes", &SystemSettings::minTransferMinutes, 0},
    {"maxWaitMinutes", &SystemSettings::maxWaitMinutes, 1},
    {"departureCutoffMinutes", &SystemSettings::departureCutoffMinutes, 0},
    {"maxSearchResults", &SystemSettings::maxSearchResults, 1}
}};

ServiceResult decodeSettings(const QJsonObject &root, SystemSettings &output)
{
    SystemSettings settings;
    QStringList known{"schemaVersion", "animationEnabled", "theme", "showSeconds"};
    for (const auto &field : numbers) {
        known.append(field.name);
        const auto value = root.value(field.name);
        if (!value.isDouble() || value.toInt(-1) < field.minimum)
            return {Code::InvalidData, QString("settings.json 的 %1 必须为不小于 %2 的整数")
                                           .arg(field.name).arg(field.minimum)};
        settings.*field.member = value.toInt();
    }
    const auto unknown = json::unexpectedKey(root, known);
    if (!unknown.isEmpty())
        return {Code::InvalidData, "settings.json 存在未知字段 " + unknown};
    if (!root.value("animationEnabled").isBool())
        return {Code::InvalidData, "settings.json 的 animationEnabled 必须为布尔值"};
    if (!root.value("theme").isString())
        return {Code::InvalidData, "settings.json 的 theme 必须为字符串"};
    settings.animationEnabled = root.value("animationEnabled").toBool();
    settings.theme = root.value("theme").toString();
    if (root.contains("showSeconds")) {
        if (!root.value("showSeconds").isBool())
            return {Code::InvalidData, "settings.json 的 showSeconds 必须为布尔值"};
        settings.showSeconds = root.value("showSeconds").toBool();
    }
    if (auto result = JsonDataStore::validateSettingsData(settings); !result.ok())
        return result;
    output = settings;
    return {Code::Success, {}};
}

} // namespace

JsonDataStore::JsonDataStore(const QString &directory)
    : m_directory(QDir(directory).absolutePath())
{
}

ServiceResult JsonDataStore::validateSettingsData(const SystemSettings &settings)
{
    for (const auto &field : numbers) {
        if (settings.*field.member < field.minimum)
            return {Code::InvalidData, QString("settings.json 的 %1 不得小于 %2")
                                           .arg(field.name).arg(field.minimum)};
    }
    if (settings.theme != "dark")
        return {Code::InvalidData, "settings.json 的 theme 当前仅支持 dark"};
    return {Code::Success, {}};
}

ServiceResult JsonDataStore::checkOrderState() const
{
    if (m_directory.exists("demo-orders.json"))
        return {Code::InventoryUnavailable, "检测到课程样例，请使用独立的课程演示入口"};
    const QFileInfo state(m_directory.filePath("state.json"));
    const QFileInfo backup(m_directory.filePath("backup/state.json"));
    if (state.exists() || state.isSymLink() || backup.exists() || backup.isSymLink())
        return {Code::InventoryUnavailable, "检测到订单或备份，已阻止直接替换车次定义"};
    return {Code::Success, {}};
}

ServiceResult JsonDataStore::loadSettings(SystemSettings &output) const
{
    QJsonObject root;
    const auto read = json::readObject(m_directory.filePath("settings.json"), root);
    if (read.code == Code::NotFound) {
        output = SystemSettings{};
        return {Code::Success, "未找到 settings.json，使用默认设置"};
    }
    return read.ok() ? decodeSettings(root, output) : read;
}

ServiceResult JsonDataStore::saveSettings(const SystemSettings &settings) const
{
    if (auto check = validateSettingsData(settings); !check.ok())
        return check;

    const auto path = m_directory.filePath("settings.json");
    QJsonObject previous;
    QByteArray original;
    const auto read = json::readObject(path, previous, &original);
    if (read.ok()) {
        SystemSettings old;
        if (auto check = decodeSettings(previous, old); !check.ok())
            return check;
    } else if (read.code != Code::NotFound) {
        return read;
    }

    QJsonObject root{{"schemaVersion", schemaVersion}, {"animationEnabled", settings.animationEnabled},
                     {"theme", settings.theme}, {"showSeconds", settings.showSeconds}};
    for (const auto &field : numbers)
        root.insert(field.name, settings.*field.member);
    return json::saveObject(path, root, original);
}

} // namespace rail
