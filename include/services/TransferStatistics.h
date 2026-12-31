// 同一批订单分别读取初次成交与最新行程。
#pragma once
#include "services/StatisticsService.h"
namespace rail::stats {
ServiceResult transfers(const StatisticsSnapshot &,const Selection &,PassengerStats &);
}
