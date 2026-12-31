// 候补只读队列和历史，成功分母分开计算。
#pragma once
#include "services/StatisticsService.h"
namespace rail::stats {
ServiceResult waits(const StatisticsSnapshot &,const StatisticsQuery &,WaitStats &);
}
