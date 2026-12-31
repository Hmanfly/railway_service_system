// 本地设置的默认值。时间参数用分钟表示，界面偏好与业务数据分文件保存。
#pragma once

#include <QString>

namespace rail {

struct SystemSettings {
    int maxTransfers = 3;
    int minTransferMinutes = 15;
    int maxWaitMinutes = 120;
    int departureCutoffMinutes = 30;
    int maxSearchResults = 20;
    bool animationEnabled = true;
    QString theme = "dark";
    bool showSeconds = true;
};

} // namespace rail
