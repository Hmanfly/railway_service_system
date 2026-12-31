// 订单文件映射，兼容读取 v1 至 v3，写入 v4。值校验和跨记录约束由准备候选状态的过程统一处理。
#pragma once

#include "infrastructure/StateDataStore.h"
#include <QJsonObject>

namespace rail::json {
inline constexpr int stateVersion = 4;
ServiceResult decodeState(const QJsonObject &root, bool demo, StateData &output);
QJsonObject encodeState(const StateData &data, bool demo);
} // namespace rail::json
