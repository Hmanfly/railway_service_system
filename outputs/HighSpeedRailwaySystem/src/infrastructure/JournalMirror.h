// 权威日志内嵌在各自主文件中。以下只维护可追补的追加式阅读副本。
#pragma once
#include "infrastructure/StateDataStore.h"
#include <QJsonArray>
namespace rail {
ServiceResult appendProjection(const QDir &directory,const TicketJournal &journal,const QJsonArray &maintenance={}) noexcept;
bool hasTicketEvidence(const QDir &dir);
}
