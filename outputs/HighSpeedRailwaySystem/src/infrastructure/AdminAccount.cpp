// 本机账户的原子创建与校验。只保存随机盐和口令派生结果。
#include "infrastructure/AdminAccount.h"
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QPasswordDigestor>
#include <QRandomGenerator>
#include <QSaveFile>

namespace rail {
namespace {
using Code = ServiceResult::Code;
QByteArray derive(const QString &password, const QByteArray &salt)
{
    return QPasswordDigestor::deriveKeyPbkdf2(QCryptographicHash::Sha256, password.toUtf8(), salt, 600000, 32);
}
}

bool AdminAccount::exists() const
{
    const QFileInfo info(m_file);
    return info.exists() || info.isSymLink();
}

ServiceResult AdminAccount::create(const QString &name, const QString &password) const
{
    if (name.trimmed().isEmpty() || name.size() > 64) return {Code::InvalidQuery,"请输入管理员账号"};
    if (password.trimmed().size() < 8 || password.size() > 128) return {Code::InvalidQuery,"密码需为 8 至 128 个字符"};
    if (!QDir().mkpath(QFileInfo(m_file).absolutePath())) return {Code::WriteError,"无法创建账户目录"};
    QLockFile lock(m_file + ".lock");
    if (!lock.tryLock(0) || exists()) return {Code::Locked,"账户已存在或正在创建，请重新打开登录窗口"};
    QByteArray salt(16, Qt::Uninitialized);
    for (auto &byte : salt) byte = char(QRandomGenerator::system()->bounded(256));
    const auto key = derive(password, salt);
    if (key.size() != 32) return {Code::WriteError,"无法创建账户"};
    const auto data = QJsonDocument(QJsonObject{{"schemaVersion",1}, {"user",name.trimmed()},
        {"salt",QString::fromLatin1(salt.toHex())}, {"key",QString::fromLatin1(key.toHex())}}).toJson();
    QSaveFile file(m_file);
    if (!file.open(QIODevice::WriteOnly) || !file.setPermissions(QFile::ReadOwner | QFile::WriteOwner)
        || file.write(data) != data.size() || !file.commit()) return {Code::WriteError,"账户未保存，请检查本机目录权限"};
    return {Code::Success,{}};
}

ServiceResult AdminAccount::verify(const QString &name, const QString &password) const
{
    QFile file(m_file);
    if (!file.open(QIODevice::ReadOnly) || file.size() > 4096) return {Code::ReadError,"无法读取管理员账户"};
    const auto obj = QJsonDocument::fromJson(file.readAll()).object();
    const auto salt = QByteArray::fromHex(obj["salt"].toString().toLatin1());
    const auto key = QByteArray::fromHex(obj["key"].toString().toLatin1());
    if (obj["schemaVersion"] != 1 || obj["user"].toString().isEmpty() || salt.size()!=16 || key.size()!=32
        || obj["salt"] != QString::fromLatin1(salt.toHex()) || obj["key"] != QString::fromLatin1(key.toHex()))
        return {Code::InvalidData,"管理员账户文件异常，已停止登录"};
    const auto actual = derive(password, salt);
    if (actual.size() != key.size()) return {Code::InvalidQuery,"无法验证账户"};
    unsigned difference = 0;
    for (int i=0; i<key.size(); ++i) difference |= unsigned(actual.at(i) ^ key.at(i));
    if (difference || name.trimmed()!=obj["user"].toString()) return {Code::InvalidQuery,"账号或密码错误"};
    return {Code::Success,{}};
}
}
