// 使用 QFile 读取完整对象，使用 QSaveFile 将已验证内容写入同目录临时文件。
#include "JsonFile.h"


#include <QRegularExpression>
#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonParseError>

namespace rail::json {
using Code = ServiceResult::Code;

// 在进行任何类型转换前检查字段。JSON 的 null 只用于没有对应时刻的端点。
QString checkFields(const QJsonObject &object, const QStringList &fields)
{
    for (const auto &field : fields) {
        if (!object.contains(field))
            return field + " 缺失";
    }
    const auto extra = json::unexpectedKey(object, fields);
    return extra.isEmpty() ? QString() : extra + " 为未知字段";
}

bool parseTime(const QJsonValue &value, QDateTime &time)
{
    if (value.isNull()) {
        time = {};
        return true;
    }
    // 限定至毫秒并要求显式偏移，避免运行电脑的本地时区改变时刻含义。
    static const QRegularExpression format(
        R"(^[0-9]{4}-[0-9]{2}-[0-9]{2}T(?:[01][0-9]|2[0-3]):[0-5][0-9]:[0-5][0-9](?:\.[0-9]{1,3})?(?:Z|[+-](?:(?:0[0-9]|1[0-3]):[0-5][0-9]|14:00))\z)");
    if (!value.isString() || !format.match(value.toString()).hasMatch())
        return false;
    time = QDateTime::fromString(value.toString(), Qt::ISODateWithMs);
    return time.isValid();
}

QJsonValue encodeTime(const QDateTime &time)
{
    if (!time.isValid())
        return QJsonValue::Null;
    const auto format = time.time().msec() ? Qt::ISODateWithMs : Qt::ISODate;
    return time.toOffsetFromUtc(time.offsetFromUtc()).toString(format);
}

QString unexpectedKey(const QJsonObject &object, const QStringList &allowed)
{
    for (auto it = object.cbegin(); it != object.cend(); ++it) {
        if (!allowed.contains(it.key()))
            return it.key().isEmpty() ? QStringLiteral("<空字段名>") : it.key();
    }
    return {};
}

ServiceResult readObject(const QString &path, QJsonObject &object, QByteArray *original, int maxVersion)
{
    const QFileInfo info(path);
    if (info.isSymLink())
        return {Code::ReadError, path + " 为符号链接，需使用普通文件"};
    if (!info.exists()) {
        const QFileInfo parent(info.absolutePath());
        if (parent.exists() && (!parent.isDir() || !parent.isReadable()))
            return {Code::ReadError, parent.filePath() + " 不是可读目录"};
        return {Code::NotFound, path + " 不存在"};
    }
    if (!info.isFile())
        return {Code::ReadError, path + " 不是普通文件"};

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {Code::ReadError, path + " 无法打开，" + file.errorString()};
    const QByteArray bytes = file.readAll();
    if (file.error() != QFileDevice::NoError)
        return {Code::ReadError, path + " 读取失败，" + file.errorString()};

    QJsonParseError error;
    const auto document = QJsonDocument::fromJson(bytes, &error);
    if (error.error != QJsonParseError::NoError)
        return {Code::InvalidData, QString("%1 在字节 %2 处解析失败，%3")
                                       .arg(path).arg(error.offset).arg(error.errorString())};
    if (!document.isObject())
        return {Code::InvalidData, path + " 的根节点必须为对象"};
    const auto root = document.object();
    const auto version = root.value("schemaVersion");
    if (!version.isDouble() || version.toInt(-1) < 0)
        return {Code::InvalidData, path + " 缺少有效的整数 schemaVersion"};
    if (version.toInt() < 1 || version.toInt() > maxVersion)
        return {Code::UnsupportedVersion, path + " 不支持该 schemaVersion " + QString::number(version.toInt())};

    object = root;
    if (original)
        *original = bytes;
    return {Code::Success, {}};
}

ServiceResult commit(QSaveFile &file, const QByteArray &bytes)
{
    // 禁用直接写入降级。写不完整时取消临时文件，只有 commit 成功才替换原件。
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly))
        return {Code::WriteError, file.fileName() + " 无法创建临时文件，" + file.errorString()};
    if (file.write(bytes) != bytes.size()) {
        const auto reason = file.errorString();
        file.cancelWriting();
        return {Code::WriteError, file.fileName() + " 写入不完整，" + reason};
    }
    if (!file.commit())
        return {Code::WriteError, file.fileName() + " 提交失败，" + file.errorString()};
    return {Code::Success, {}};
}

ServiceResult saveObject(const QString &path, const QJsonObject &object, const QByteArray &original)
{
    const auto bytes = QJsonDocument(object).toJson(QJsonDocument::Indented);
    const QFileInfo info(path);
    const QDir directory = info.absoluteDir();
    if (!directory.mkpath("."))
        return {Code::WriteError, directory.path() + " 无法创建数据目录"};

    // 每次覆盖前保留上一份已验证原文。备份失败则正式文件也不变。
    if (!original.isEmpty()) {
        if (!directory.mkpath("backup"))
            return {Code::WriteError, directory.path() + " 无法创建 backup 目录"};
        const auto backupPath = directory.filePath("backup/" + info.fileName());
        if (QFileInfo(directory.filePath("backup")).isSymLink() || QFileInfo(backupPath).isSymLink())
            return {Code::WriteError, backupPath + " 备份路径不能为符号链接"};
        QSaveFile backup(backupPath);
        if (auto result = commit(backup, original); !result.ok())
            return result;
    }
    QSaveFile file(path);
    return commit(file, bytes);
}

} // namespace rail::json
