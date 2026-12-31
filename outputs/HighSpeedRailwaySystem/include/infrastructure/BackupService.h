// 归档保留原始字节。恢复单个文件时要求关联文件与备份完全一致。
#pragma once
#include "infrastructure/StateDataStore.h"
#include "models/SystemSettings.h"

namespace rail {
struct RestorePreview {
    QString summary;
    QByteArray token;
};
class BackupService final {
public:
    using Publish=std::function<void(const SystemSettings &,bool)>;
    BackupService(BookingState &state,const StateDataStore &store,Publish publish);
    QStringList archives() const;
    QString status() const;
    ServiceResult create(QString &name);
    ServiceResult verify(const QString &name,const QString &file,RestorePreview &preview);
    ServiceResult restore(const QString &name,const QString &file,const RestorePreview &confirmed);
private:
    struct Snapshot;
    ServiceResult check(const QDir &dir,Snapshot &snapshot,bool archive) const;
    ServiceResult execute(const QString &,const QString &,RestorePreview &,const QByteArray *,SystemSettings &);
    BookingState &m_state;
    const StateDataStore &m_store;
    Publish m_publish;
};
}
