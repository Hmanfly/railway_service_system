// 正式订单与最新行程维度。
#pragma once
#include "services/StatisticsService.h"
namespace rail::stats {
ServiceResult passengers(const StatisticsSnapshot &,const Selection &,PassengerStats &);
}
