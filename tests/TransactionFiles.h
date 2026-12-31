// 购票与退票共用真实 QSaveFile 的故障注入点。退出钩子只用于专用子进程。
#pragma once
#include <QSaveFile>
#include <cstdlib>
#include <utility>

namespace bookingFixture {
class FaultFile final : public QSaveFile {
public:
    FaultFile(const QString &path, QString kind) : QSaveFile(path), m_kind(std::move(kind)) {}
protected:
    qint64 writeData(const char *bytes, qint64 length) override
    {
        if (m_kind == "disk-error")
            return -1;
        if (m_kind == "short-write")
            return QSaveFile::writeData(bytes, length / 2);
        auto written = QSaveFile::writeData(bytes, length);
        cancelWriting(); // 全部字节写入后强制使 commit 失败。
        return written;
    }
private:
    QString m_kind;
};

// 主文件已提交，save 返回前析构文件对象。仅在专用测试子进程中跳过所有栈清理。
class StopAfterCommit final : public QSaveFile {
public:
    using QSaveFile::QSaveFile;
    ~StopAfterCommit() override { std::_Exit(86); }
};

} // namespace bookingFixture
