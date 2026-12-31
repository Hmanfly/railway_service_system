// 每个本机用户仅配置一个管理员，凭据与可切换的票务数据目录分开存放。
#pragma once
#include "common/ServiceResult.h"

namespace rail {
class AdminAccount final {
public:
    explicit AdminAccount(const QString &file) : m_file(file) {}
    bool exists() const;
    // 创建和登录分开，文件损坏、竞争创建均禁止覆盖。
    [[nodiscard]] ServiceResult create(const QString &name, const QString &password) const;
    [[nodiscard]] ServiceResult verify(const QString &name, const QString &password) const;
private:
    QString m_file;
};
}
