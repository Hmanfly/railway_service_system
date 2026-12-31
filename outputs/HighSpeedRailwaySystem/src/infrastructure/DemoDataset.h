// 从内置资源读取练习线路，完整演示数据只安装在临时目录。
#pragma once

#include "common/ServiceResult.h"
#include "models/Train.h"

namespace rail::demo {
ServiceResult readTemplates(QVector<Train> &runs);
ServiceResult install(const QString &directory);
} // namespace rail::demo
