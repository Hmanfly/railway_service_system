// v3 动态记录的严格映射。跨集合校验由 validateActivity 在恢复和提交前统一执行。
#pragma once
#include "infrastructure/StateDataStore.h"
#include <QJsonObject>

namespace rail::json {
inline const QStringList activityFields{"waitOrders", "nextWaitSequence", "pendingInventoryEvents",
                                         "processedInventoryEventIDs", "operationLogs"};
ServiceResult decodeActivity(const QJsonObject &root, StateData &data);
void encodeActivity(QJsonObject &root, const StateData &data);
ServiceResult validateActivity(const StateData &data);
} // namespace rail::json
