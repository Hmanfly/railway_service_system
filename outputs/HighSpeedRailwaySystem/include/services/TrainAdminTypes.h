// 维护只接收静态定义，预览绑定用户打开编辑器时的两个文件版本。
#pragma once
#include "infrastructure/StateDataStore.h"

namespace rail {
struct TrainReferenceReport {
    int activeOrderCount=0,historicalOrderCount=0;
    int waitingWaitOrderCount=0,historicalWaitOrderCount=0;
    int changeHistoryReferenceCount=0,pendingInventoryEventCount=0;
    bool canDelete() const;
    bool canEdit() const { return canDelete(); }
    QString reason() const;
};

enum class AdminAction { Create, Edit, Copy, Remove, Import };
struct AdminRequest {
    AdminAction action=AdminAction::Create;
    QString source;
    QVector<Train> definitions;
    bool skipConflicts=false;
};
struct AdminPreview {
    QByteArray token;
    QVector<Train> before,after;
    QStringList affected,skipped;
    TrainReferenceReport references;
    QStringList checks;
};
struct AdminFilter {
    QString id,number,origin,destination;
    QDate day;
    bool matches(const Train &run) const;
};
using ReferenceIndex=QHash<QString,TrainReferenceReport>;
ReferenceIndex trainReferences(const BookingState &state);
}
