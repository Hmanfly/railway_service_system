// 仅格式化显示值；负金额先分别取整元和余分，以兼容最小整数。
#pragma once
#include "services/StatisticsService.h"
namespace rail::ui::statText {
inline QString money(std::optional<Money> value)
{
    if (!value) return "—";
    return QString("%1¥%2.%3").arg(*value<0?"−":"").arg(qAbs(*value/100)).arg(qAbs(*value%100),2,10,QChar('0'));
}
inline QString decimal(std::optional<double> value)
{
    return value?QString::number(*value,'f',1):QString("—");
}
inline QString percent(std::optional<double> value)
{
    return value?decimal(*value*100)+"%":QString("—");
}
inline QString rate(qint64 part,qint64 total)
{
    return total?percent(double(part)/total):QString("—");
}
inline const QStringList states={"等待中","成功兑现","主动取消","已过期","处理失败"};
inline const QStringList trips={"直达","一次换乘","两次换乘","三次及以上"};
}
