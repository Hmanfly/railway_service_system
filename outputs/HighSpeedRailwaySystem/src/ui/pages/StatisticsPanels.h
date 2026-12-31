// 各分析面板共享展示工具，不接收管理器。
#pragma once
#include "services/StatisticsTypes.h"
class QWidget;
namespace rail::ui {
QWidget *analysisPanels(const StatisticsResult &r,bool animate,int tab);
}
