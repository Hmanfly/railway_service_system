// 存储层内部共用的文件边界、版本检查和原子提交。
#pragma once

#include "common/ServiceResult.h"

#include <QDateTime>
#include <QJsonObject>
#include <QSaveFile>

namespace rail::json {

QString checkFields(const QJsonObject &object, const QStringList &fields);
bool parseTime(const QJsonValue &value, QDateTime &time);
QJsonValue encodeTime(const QDateTime &time);
ServiceResult readObject(const QString &path, QJsonObject &object, QByteArray *original = nullptr,
                         int maxVersion = 1);
ServiceResult commit(QSaveFile &file, const QByteArray &bytes);
ServiceResult saveObject(const QString &path, const QJsonObject &object, const QByteArray &original);

// 返回第一个意外字段。拒绝未知格式以免重写文件时静默丢弃未来版本数据。
QString unexpectedKey(const QJsonObject &object, const QStringList &allowed);

} // namespace rail::json
