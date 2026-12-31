// 管理指定目录下的版本化 JSON 文件。只读写值对象，不持有管理器或 UI。
#pragma once

#include "common/ServiceResult.h"
#include "models/SystemSettings.h"
#include "models/Train.h"

#include <QDir>
#include <QJsonObject>
#include <QJsonArray>

namespace rail {

class JsonDataStore {
public:
    static constexpr int schemaVersion = 1;

    explicit JsonDataStore(const QString &directory);
    [[nodiscard]] QString directory() const { return m_directory.absolutePath(); }

    // 失败时保持输出不变。车次文件缺失返回 NotFound，设置文件缺失返回默认设置。
    [[nodiscard]] ServiceResult loadTrains(QVector<Train> &output) const;
    [[nodiscard]] ServiceResult loadTrains(QVector<Train> &output, QByteArray &digest) const;
    [[nodiscard]] ServiceResult loadSettings(SystemSettings &output) const;
    // 同一编解码供静态维护、纯定义导出和恢复验证。日志随权威车次文件提交。
    static ServiceResult readPlans(const QString &path,QVector<Train> &out,QByteArray *bytes=nullptr,
                                   QJsonArray *journal=nullptr);
    static QJsonObject encodePlans(const QVector<Train> &plans,const QJsonArray &journal={});
    // 兼容无订单的车次导入路径，已有动态文件时禁止直接覆盖定义。
    [[nodiscard]] ServiceResult checkOrderState() const;

    // 先校验完整快照和已有文件，任一步失败均不覆盖正式文件。
    [[nodiscard]] ServiceResult saveTrains(const QVector<Train> &trains) const;
    [[nodiscard]] ServiceResult saveSettings(const SystemSettings &settings) const;

    [[nodiscard]] static ServiceResult validateTrainData(const QVector<Train> &trains);
    [[nodiscard]] static ServiceResult validateSettingsData(const SystemSettings &settings);

private:
    QDir m_directory;
};

} // namespace rail
