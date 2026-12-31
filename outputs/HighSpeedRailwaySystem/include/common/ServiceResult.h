// 管理层与后续服务共用的写操作结果。调用方按代码分支，消息用于解释原因。
#pragma once

#include <QString>

namespace rail {

struct ServiceResult {
    enum class Code { Success, InvalidID, DuplicateID, NotFound, InUse,
                      InvalidData, UnsupportedVersion, ReadError, WriteError, InvalidQuery,
                      InvalidInterval, InsufficientSeats, SeatConflict, InventoryUnavailable,
                      Locked, StaleState, DuplicateRequest, CutoffPassed };

    Code code;
    QString message;

    [[nodiscard]] bool ok() const noexcept { return code == Code::Success; }
};

} // namespace rail
