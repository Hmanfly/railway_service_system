// 仅统计当前格子，返回带匿名座位矩阵的可交互结果。
#pragma once
#include "services/StatisticsService.h"
namespace rail::stats {
ServiceResult inventory(const StatisticsSnapshot &,const StatisticsQuery &,const PassengerStats &,InventoryStats &);
}
