// 财务只从正式交易凭证计算，日志仅参与订单来源判定。
#pragma once
#include "services/StatisticsService.h"
namespace rail::stats {
ServiceResult financial(const StatisticsSnapshot &,const Selection &,Finance &);
}
