// UTF-8 BOM、CRLF、双引号转义和原子提交。金额以整数分呈现。
#include "infrastructure/StatisticsCsv.h"
#include "services/StatisticsService.h"
#include <QSaveFile>
#include <QFileInfo>
#include <QRegularExpression>
namespace rail {
namespace {
QString text(QString s)
{
    static const QRegularExpression formula(R"(^[\s\p{C}\p{Z}]*[=+@\-＝＋＠－])");
    if (formula.match(s).hasMatch() || s.startsWith('\t') || s.startsWith('\r') || s.startsWith('\n'))
        s.prepend('\'');
    return "\""+s.replace("\"","\"\"")+"\"";
}
QString n(qint64 value) { return QString::number(value); }
QString money(std::optional<Money> value) { return value?n(*value):"未知"; }
QString decimal(std::optional<double> value) { return value?QString::number(*value,'f',4):"不适用"; }
QString rate(qint64 a,qint64 b) { return b?decimal(double(a)/b):"不适用"; }

void financial(QStringList &lines,const stats::Finance &f,Report kind)
{
    if (kind==Report::Finance) {
        lines<<"指标,金额（分）或数量";
        lines<<"首次成交（分）,"+n(f.sales)<<"直接购票（分）,"+n(f.direct)<<"候补出票（分）,"+n(f.fulfilled)
             <<"来源未知（分）,"+n(f.unknown)<<"改签补款（分）,"+n(f.payments)<<"改签退差（分）,"+n(f.differences)
             <<"已知整单退款（分）,"+n(f.refunds)<<"缺退款凭证（笔）,"+n(f.missingRefunds)
             <<"净收入（分）,"+money(f.net)<<"当前有效票款（分）,"+n(f.activeAmount)
             <<"平均成交（分）,"+(f.meanSale?n(*f.meanSale):"不适用")<<"售票（张）,"+n(f.tickets)
             <<"已知退票（张）,"+n(f.refundedTickets)<<"核对,"+text(f.reconciliation);
        return;
    }
    lines<<"交易组起日,首次成交（分）,改签补款（分）,改签退差（分）,已知整单退款（分）,净收入（分）,售票（张）,已知退票（张）";
    for (auto it=f.trends.cbegin();it!=f.trends.cend();++it) {
        const auto &v=it.value();
        lines<<QStringList{it.key().toString(Qt::ISODate),n(v.sales),n(v.payments),n(v.differences),
                           n(v.refunds),money(v.net),n(v.tickets),n(v.refundedTickets)}.join(',');
    }
}
void resources(QStringList &lines,const stats::InventoryStats &inv,Report kind)
{
    lines<<(kind==Report::Trains?"运行实例,车次,始发日,段席位,有效订单,物理座,占用格,空闲格,全程余票,区间客座率（比例）"
                               :"运行实例,车次,始发日,起站,到站,容量,占用,区间余票,区间客座率（比例）");
    for (const auto &r:inv.runs) {
        auto prefix=text(r.runID)+","+text(r.number)+","+r.date.toString(Qt::ISODate)+",";
        if (kind==Report::Trains) {
            lines<<prefix+QStringList{n(r.sold),n(r.active),n(r.seats),n(r.occupied),n(r.cells-r.occupied),
                                     n(r.through),rate(r.occupied,r.cells)}.join(',');
        } else for (const auto &i:r.intervals)
            lines<<prefix+QStringList{text(i.from),text(i.to),n(i.capacity),n(i.occupied),n(i.available()),rate(i.occupied,i.capacity)}.join(',');
    }
}
}
QStringList StatisticsCsv::names()
{
    return {"财务统计","交易趋势","车次运营","区间客座率","候补兑现"};
}
QString StatisticsCsv::scope(const StatisticsResult &r)
{
    const auto &q=r.query;
    const QStringList states={"有效","退票","取消"},kinds={"全部","直达","换乘"},
        sources={"全部","直接","候补","未知"},groups={"日","周","月"};
    return QString("%1 · UTC+8 · %2 · 按%3 · 候补%4 · %5 · %6 · %7 · %8 · %9")
        .arg(q.allTime()?"全部时间":"["+q.start.toString(Qt::ISODate)+","+q.end.toString(Qt::ISODate)+")",
             q.basis==DateBasis::Departure?"首段乘车日":"交易日",groups.value(int(q.group)),
             q.completedWaits?"完成日":"创建日",q.runID.isEmpty()?(q.trainNumber.isEmpty()?QString("全部实例"):q.trainNumber):q.runID,
             q.seatClass?stats::className(*q.seatClass):"全部席别",q.status?states.value(int(*q.status)):"全部状态",
             kinds.value(int(q.journey)),"来源"+sources.value(int(q.source)));
}
QByteArray StatisticsCsv::encode(const StatisticsResult &r,Report kind)
{
    QStringList lines;
    lines<<text(names().value(int(kind)))+","+text(r.demo?"课程模拟数据":"本地数据")+",revision,"+n(r.revision)
         <<"生成时间,"+text(r.generatedAt.toString(Qt::ISODateWithMs))<<"范围,"+text(scope(r))
         <<"口径,最新行程匹配整单。库存为当前格数快照，仅乘车模式限定始发日。候补独立按申请筛选。";
    for (const auto &warning:r.warnings) lines<<"提示,"+text(warning);
    if (kind==Report::Finance || kind==Report::Trend) financial(lines,r.finance,kind);
    else if (kind==Report::Trains || kind==Report::Intervals) resources(lines,r.inventory,kind);
    else {
        auto &w=r.waits;
        lines<<"申请,等待,兑现,取消,过期,失败,成功占比,已结束兑现率,平均兑现分钟,最长兑现分钟,平均尝试,总跳过,多段申请,多段兑现,单段申请,单段兑现,平均跳过,最多跳过,曾被跳过的申请";
        lines<<QStringList{n(w.total),n(w.waiting),n(w.fulfilled),n(w.cancelled),n(w.expired),n(w.failed),
            decimal(w.success),decimal(w.closedSuccess),decimal(w.meanMinutes),decimal(w.maxMinutes),
            decimal(w.meanAttempts),n(w.bypasses),n(w.multi),n(w.multiFulfilled),n(w.total-w.multi),n(w.fulfilled-w.multiFulfilled),
            decimal(w.meanBypass),n(w.maxBypass),n(w.bypassed)}.join(',');
    }
    return QByteArray::fromHex("efbbbf")+lines.join("\r\n").toUtf8()+"\r\n";
}
ServiceResult StatisticsCsv::save(const StatisticsResult &r,Report kind,const QString &path)
{
    if (QFileInfo(path).suffix().compare("csv",Qt::CaseInsensitive) || QFileInfo(path).isSymLink() || !r.generatedAt.isValid())
        return {ServiceResult::Code::WriteError,"请选择有效的 CSV 文件路径与统计结果"};
    QSaveFile file(path);
    auto bytes=encode(r,kind);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes)!=bytes.size() || !file.commit())
        return {ServiceResult::Code::WriteError,"报表保存失败，"+file.errorString()};
    return {ServiceResult::Code::Success,"已导出 "+path};
}
}
