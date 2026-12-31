// 只读历史链校验与区间净释放计算，恢复和提交共用。
#pragma once
#include "models/Order.h"
#include "models/InventoryChangeEvent.h"
namespace rail::changes {
QVector<ReleasedInterval> released(const ChangeRecord &record);
bool validHistory(const Order &order);
}
