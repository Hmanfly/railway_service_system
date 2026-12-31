# 本地数据格式 · 车次与设置 v1，动态票务 v4

## v0.9.1 · 维护和备份协议

- trains.json 保留根版本 1 和有序 trains，新读者兼容无日志文件。首次维护后增加可选 maintenance 数组。每项含 schemaVersion 1、唯一 id、ISO time、action、source、非空 runs 和当时的票务 revision。保存前检查重复标识、时间与必要字段。旧版本严格字段检查可能拒绝新文件，跨版本交换请导出纯定义。
- state.json 保留 v4，改签按原有 previousSchedule、newSchedule 快照保存实际端点。显式授权只纳入请求确认摘要，不重写旧记录。settings.json 保持 v1，maxWaitMinutes 至少 1，departureCutoffMinutes 非负，theme 仅 dark。
- operation_logs.jsonl 每行一条追加式 JSON。票务以 logID 去重，含 operationType、operationTime、orderID、waitOrderID、description、result 和 revision。维护行以 id 标识、携带计划操作与结果。恢复行附目标和来源。副本无乘客名单及手机号。权威记录在主文件，补齐按钮按编号追补，遇到坏行请先保留原件并检查，不能直接截断历史。
- 写前上一版位于 backup 下同名文件。手动归档为 backup/snapshot-日期-时间-毫秒-随机后缀，名称使用 UTC。manifest.json 的 schemaVersion 为 1，sha256 按已存在文件名记录小写十六进制原文摘要。归档包含业务个人信息，需与正式目录同等保管。摘要用于发现意外变化，不能抵抗同时篡改清单和文件。恢复见[兼容性与覆盖保护](TRAIN_ADMIN_DESIGN.md)。

## 第七阶段 B · 派生统计与导出

本阶段不改变任何持久化业务格式。v1 至 v4 继续通过原加载器读取。统计快照仅存在于内存。未持久化来源证据的旧订单计入未知，缺退款凭证时显示笔数并暂停相关净额。详见[指标字典](STATISTICS_METRICS.md)。

[五种 CSV](../src/infrastructure/StatisticsCsv.cpp) 使用 UTF-8 BOM、逗号、CRLF。首行为报表名、数据模式、revision 及其值，其后写生成时间、日期范围和筛选、适用口径、可选提示，再写字段名及数据。导入表格时从字段名行开始读。趋势桶日期使用 ISO 日期，生成时间带 +08:00。钱为有符号整数分，比例为 0 至 1 的小数并保留四位，时长为分钟。无法推导的资金写「未知」，空比率写「不适用」。

- 财务报表列出首次成交构成、改签、已知退款、缺证笔数、净额及核对。交易趋势按所选日、周、月列出发生交易的组。
- 车次报表逐实例写物理座、区间格、全程可用量、段席位、关联有效订单与占用比例。区间报表保留各自站对。候补报表含终态、两种比率、等待时长、调度次数及单段与多段申请。
- 文本加双引号并双写内嵌引号，保留内嵌换行。前置空白或控制字符后出现公式起始符时添加单引号，真实负数由程序输出为整数。无乘客姓名和手机号。只接收 .csv 目标且不跟随目标符号链接，QSaveFile 完整写入后提交。

## 改签记录与兼容边界

v4 的每个订单都需要 changeHistory 数组，初始为空。v1 至 v3 缺省为空，旧文件第一次成功写入前保存原文。仅打开旧文件不会主动迁移，启动若有候补待办则调度本身也可能产生写事务。历史以 committedRevision 升序追加，同一时刻可以多次改签。见 [ChangeJson](../src/infrastructure/ChangeJson.cpp)。

|字段|定义|
|---|---|
|changeID、orderID、idempotencyKey、changeTime|CH- 加 32 位 UUID、原订单号、请求键、含时区成交时刻。|
|previousRevision、committedRevision|全局业务修订，后者等于前者加一。相邻记录允许夹有其他交易。|
|previousLegs、newLegs|有序数组。每项含 runID、trainNumber、fromIndex、toIndex、fromStation、toStation、departureTime、arrivalTime、seatClass、seatIDs 和 farePerTicket。仅历史快照中席别用 0、1、2 分别表示二等、一等和商务。|
|previousAmount、newAmount、priceDifference|改签前后全体票款与有符号新减旧，单位为整数分。|
|settlementType、settlementStatus|0 无差额、1 补款、2 退款。仅写入 SETTLED。|
|confirmation、checksum|确认摘要及该记录去除 checksum 后紧凑 JSON 的 SHA-256，均为小写十六进制。用于确认重放和检测损坏，不是数字签名。|

相邻记录的前后行程、金额和时刻必须连续。最终快照要匹配当前订单，首份旧段用于核验购票日志与候补兑现关联。旧车次已删除仍能回看。最新段依赖现有车次定义，时刻或物理座位不一致会暂停恢复。整单退票保留全部历史。

应用使用 UTF-8 JSON。`trains.json`、`state.json` 和 `settings.json` 都以对象为根。车次与设置只支持整数版本 1，订单读取版本 1 至 4，写入版本 4。当前版本严格检查类型和字段，拒绝未知字段、错误版本和缺失的必填项，防止保存时丢弃未识别的信息。下次扩展应先定义旧版本的读取、迁移和回归测试，再启用新版本写入。下方车次仅供说明和隔离测试，正式目录不预置车次。独立的 `data/demo/` 仅经「课程演示」加载。

## trains.json

```json
{
  "schemaVersion": 1,
  "trains": [
    {
      "runID": "night-1",
      "trainNumber": "G101",
      "serviceDate": "2026-12-20",
      "stations": [
        {"stationName": "甲站", "arrivalTime": null, "departureTime": "2026-12-20T23:30:00+08:00"},
        {"stationName": "乙站", "arrivalTime": "2026-12-21T00:05:00+08:00", "departureTime": "2026-12-21T00:10:00+08:00"},
        {"stationName": "丙站", "arrivalTime": "2026-12-21T00:40:00+08:00", "departureTime": null}
      ],
      "segmentFares": [
        {"second": 1250, "first": 2000},
        {"second": 1750, "first": 2500}
      ],
      "seats": [
        {"seatID": "1-1A", "carriageNumber": 1, "rowNumber": 1, "seatLabel": "A", "seatClass": "second", "seatPosition": "window"},
        {"seatID": "2-1C", "carriageNumber": 2, "rowNumber": 1, "seatLabel": "C", "seatClass": "first", "seatPosition": "aisle"}
      ]
    }
  ]
}
```

|字段|含义与检查|
|---|---|
|trains|按文件顺序加载。空数组表示已加载的空集合。缺失文件返回 NotFound。|
|runID|整个文件内唯一的运行实例标识。标识、站名和座位标签使用非空字符串，不允许首尾空白或空字符。|
|trainNumber|本工程约定一个大写英文字母加 1～5 位数字，首位数字非零。允许同号多日运行。|
|serviceDate|ISO 始发日 YYYY-MM-DD，与始发站发车日期相同。查询条件的日期指旅客在所选站上车的当地日期。|
|stations|至少两项，站名不可重复，按行驶顺序保存。每站三个字段必须存在。首站 arrivalTime、末站 departureTime 可以为 null。|
|arrivalTime、departureTime|ISO 8601 完整时刻到秒，可有 1～3 位小数，必须带 Z 或 ±HH:MM，绝对偏移不超过 14 小时。下一站到达须晚于上一站出发，本站停留时间不能为负。|
|segmentFares|站点数减一项，第 i 项对应第 i 站到第 i+1 站。所有区间提供相同的非空席别集合。每项是正整数分，同席全程之和不超出 qint64。second、first、business 分别对应二等座、一等座、商务座。|
|seats|座位定义数组，可为空。车厢号和排号为正整数。车内 seatID 唯一，车厢、排号和座位标签的组合也唯一。seatClass 必须有对应票价。seatPosition 可为 window、aisle 或 middle。|

往返保存保持站点和车次的数组顺序、时间点、时区偏移、毫秒和整数分。零偏移可以规范化为 Z。座位的 `occupiedByOrderID` 仅用于运行时，不读写进车次定义。示例中甲到丙二等座为 3000 分，12 月 21 日乙到丙为 1750 分。票价单独计算，实际余票由所选席别的物理座位和全段占用共同决定。

## settings.json

文件缺失时使用以下默认值，启动不会自动创建文件。除可选的 `showSeconds`（省略时为 true）外，所有字段必填。

```json
{
  "schemaVersion": 1,
  "maxTransfers": 3,
  "minTransferMinutes": 15,
  "maxWaitMinutes": 120,
  "departureCutoffMinutes": 30,
  "maxSearchResults": 20,
  "animationEnabled": true,
  "theme": "dark",
  "showSeconds": true
}
```

- 数值参数均为 int 范围内的整数。maxTransfers、minTransferMinutes、departureCutoffMinutes 最小为 0，maxWaitMinutes 和 maxSearchResults 最小为 1。时间参数单位为分钟。
- animationEnabled 和 showSeconds 必须为 JSON 布尔值。当前唯一已实现主题为 dark。设置窗口可修改动画、时钟秒数和结果上限，其余参数由设置文件或接口保存，后续业务接入时再启用。
- 设置出错时单独报告，首次启动沿用内存默认值，车次仍独立加载。对已有损坏文件拒绝覆盖，修复后重启加载。

## 保存与恢复

1. 先校验新快照及同名旧文件。输入文件应是普通文件，拒绝文件符号链接。整份 JSON 生成后才开始写盘。
2. 存在有效旧文件时，先通过 QSaveFile 将原始字节提交至 `backup/trains.json` 或 `backup/settings.json`，每类保留上一份。备份失败会中止本次覆盖。
3. 正式文件同样通过 QSaveFile 写临时文件，关闭直接写入降级。短写执行 cancelWriting，检查 commit 结果。单文件原子替换。动态状态的多进程锁另见下文。
4. 出错可在「系统信息」查看路径和原因。先把问题文件另存，再核对备份、修复原件或用有效备份恢复。车次可点击「重新加载车次」。加载失败时保留上次成功的内存副本，暂停查询直至重载成功。

## 第四阶段 A 的运行时数据

- 车次 JSON 仍为版本 1。JsonDataStore 只返回物理定义，此时 occupiedByOrderID 为空数组。控制器调用恢复服务后，每个物理座位有 `stations.size() - 1` 格。空字符串为空闲，非空值为拥有该格的正式订单号。该数组不会写入车次文件。
- SeatRequest 携带 fromIndex、toIndex、passengerCount 和 SeatPreference。偏好包括席别、可选位置、可选正整数车厢号、allowFallback。SeatAllocationPlan 记录 runID、起止索引、席别、人数、selectedSeatIDs、preferencesMet 和 explanation，只在内存中传递。
- TrainSearchQuery 追加默认 1 人和 AvailableOnly 模式。Timetable 显示同一查询条件下的不足或售罄车次。TrainSearchResult 追加 availableSeatCount 和 satisfiesPassengerCount。totalFare 始终为指定席别的单人区间票价。

## v0.7.1 联程映射

一次交易只有一个正式订单对象。`expectedLegCount == legs.size()`，每段 `seatIDs.size() == ticketCount`。相同下标跨段对应同一位乘客。座位键由 runID 和 seatID 共同构成。候补保留全段时刻、席别、原报价和偏好，不落盘试配座位。来源从 fulfilledOrderID 关联推导。订单金额为整数分，未新增 JSON 必填字段。

已提交的联程购票日志沿用 BOOKING_SUCCESS，description 可用“联程购票成功 · 4 段 · 2 人 · 17600 分”等格式。读取时按订单重算并精确比对，也接受旧版固定描述。旧版本程序可能拒绝新摘要，请使用当前版本读取。退票事件的 intervals 包含整单全部区间。查询预算、完成状态、取消令牌、预览摘要与座位图均只存在于内存。

## state.json · v4

以下示例配套上文的 night-1 运行实例。测试号码、旅客和订单均为格式示例。所有字段必填，不接受未知字段。乘客在名单中的序号是同一订单内的关联键。

```json
{
  "schemaVersion": 4,
  "waitOrders": [],
  "nextWaitSequence": 1,
  "pendingInventoryEvents": [],
  "processedInventoryEventIDs": [],
  "operationLogs": [],
  "mode": "local",
  "revision": 2,
  "nextOrderSequence": 2,
  "updatedAt": "2026-12-19T09:00:00+08:00",
  "orders": [
    {
      "changeHistory": [],
      "orderID": "AR-00000001-8D73F4B695E0",
      "status": "REFUNDED",
      "phoneNumber": "13000000000",
      "createTime": "2026-12-18T10:11:12.123+08:00",
      "updatedAt": "2026-12-19T09:00:00+08:00",
      "ticketCount": 1,
      "passengerNames": ["示例乘客"],
      "expectedLegCount": 1,
      "idempotencyKey": "0d42a071-7421-4721-b430-23da06f17da7",
      "legs": [
        {
          "runID": "night-1",
          "fromIndex": 0,
          "toIndex": 2,
          "seatIDs": ["1-1A"],
          "seatClass": "second",
          "farePerTicket": 3000
        }
      ],
      "totalAmount": 3000,
      "refund": {
        "refundID": "RF-8D1A62C08D9E4DA398A3F43528EB9F81",
        "orderID": "AR-00000001-8D73F4B695E0",
        "refundTime": "2026-12-19T09:00:00+08:00",
        "refundAmount": 3000,
        "refundedTicketCount": 1,
        "idempotencyKey": "example-refund-request-1"
      }
    }
  ]
}
```

|字段|类型及约束|
|---|---|
|schemaVersion、mode|版本整数 1 至 4。正式目录限定 local，演示限定 demo。|
|revision、nextOrderSequence|正 qint64。首次无文件时内存为 0 和 1。下次序号须大于现有记录数。每次交易递增 revision，普通购票或自动出票时每张正式订单增加一次 nextOrderSequence。对应计数器达到上限时拒绝需要递增它的交易。|
|updatedAt、createTime|带时区的 ISO 8601 时间，约束同车次时刻。写入时保留原偏移和毫秒，零偏移可写为 Z。创建时间不晚于订单更新时间，后者不晚于本快照更新时间。|
|orders、orderID、idempotencyKey|数组按插入顺序保存全部记录。订单号及请求键为非空字符串，在全体记录中分别唯一。订单号包含 AR- 或 DEMO-、至少八位持久化序号和 UUID 的前 12 位十六进制字符。|
|status|ACTIVE、REFUNDED、CANCELLED。统一由 occupiesInventory 判断是否占座，只有 ACTIVE 占用。历史订单同样校验物理座位，但座位可已转供他人。|
|phoneNumber、passengerNames、ticketCount|联系人号码为 1 开头的 11 位数字字符串。姓名为 1 至 64 个字符，不含首尾空白、控制符和分行符。人数 1 至 99，等于名单长度。允许同名。|
|expectedLegCount、legs|最近一次购票或改签时独立记录的正整数与实际段数相同。缺失末段即使同时改小总价也会被检测。相邻段须站名衔接，后一段发车不早于前一段到达。|
|runID、fromIndex、toIndex|运行实例必须存在。索引从零开始，0 ≤ fromIndex < toIndex < 站数，采用左闭右开区间。发到时间和站名由该运行实例提供。|
|seatIDs、seatClass|每一段的 seatIDs[i] 属于 passengerNames[i]。每段数组长度等于人数，编号互异且在该车次存在。物理席别均须与 second、first 或 business 一致。|
|farePerTicket、totalAmount|正 qint64 整数分，Qt 6 直接编解码 64 位整数。总金额等于各段成交单价乘人数后累加，乘加前检查溢出。恢复时保留成交价，不按当前票价重定价。|
|refund|v1 不含此字段。v2 至 v4 必填，ACTIVE 和 CANCELLED 对应 JSON null，REFUNDED 对应凭证对象或迁移标记 `"legacy-v1"`。|

### 退款凭证与版本迁移

上例对应历史记录迁移后的格式，旧记录不补写事件或日志。一张票原价 3000 分，已模拟退回 3000 分，成交价不变。重启后甲至丙的两个二等座区间格均空闲，同一物理座位可再售。

|凭证字段|约束|
|---|---|
|refundID|非空，全部退款凭证中唯一。新记录使用 RF- 加 UUID。|
|orderID|必须等于所在正式订单的主键。|
|refundTime|带时区和可选毫秒，等于订单 updatedAt，不早于创建时间，严格早于首段上车站发车时间。|
|refundAmount|正 qint64 整数分，等于原订单 totalAmount。仅模拟退款，无手续费。|
|refundedTicketCount|等于 ticketCount，一次退完所有乘客和所有行程。|
|idempotencyKey|非空，不能与任何订单的购票或退票请求键重复。重试时同时核对原订单与手机号。|

1. 读取旧版时保留原字节与摘要。v1 只有状态，没有退款明细。旧 REFUNDED 继续不占座，界面明确提示缺少明细，迁移时仅记录来源标记，统计不能把未知金额当作零或自动补足。
2. 加载 v1 至 v3 时不改写，不补造候补、事件或日志。下一笔写事务先校验候选状态，再将锁内读取的旧原文完整提交至 `backup/state.json`，然后原子替换主文件。迁移失败继续保留旧主文件。旧程序无法安全读取 v4，升级后请使用新版。
3. v2 至 v4 不允许以缺字段或 null 表示无凭证退票。错配、未来版本、重复键、非法时间和不完整行程都阻止加载。主文件缺失时恢复原备份字节并显示业务修订号和格式版本。主文件损坏时不会自动回退。备份可能早于最后一笔退票，使用前须核对外部凭证。

### v3 的五个新增根字段

五项必填，不存链表地址、节点、定时器、试分配或余票。v1、v2 没有这五项，解码时初始化为空集合，下一序号取 1。v4 延续这五项，v5 及以上拒绝加载。

|字段|内容|
|---|---|
|waitOrders|包含活动与历史记录。恢复时按 sequenceNumber 排序，只有 WAITING 进入自写队列。|
|nextWaitSequence|正 qint64，大于任一已分配的原序号。与 nextOrderSequence 互相独立。|
|pendingInventoryEvents|按 revision 递增，SEATS_RELEASED 对应整单退票，CHANGE_RELEASED 对应改签的净释放。|
|processedInventoryEventIDs|已完成的 refundID 或 changeID 字符串数组，唯一且与待办不相交。|
|operationLogs|只追加结构化记录。相同修订号代表同一次原子提交。|

#### waitOrders 的元素

- waitOrderID 映射 waitID，sequenceNumber 正且唯一。status 仅为 WAITING、FULFILLED、CANCELLED、EXPIRED 或 FAILED。phoneNumber、passengerNames、ticketCount 和 idempotencyKey 沿用购票规则，跨购票、退票和候补请求键去重。
- expectedLegCount 等于非空 legs 的长度。每段保存 runID、trainNumber、fromStation、toStation、fromIndex、toIndex、departureTime、arrivalTime、farePerTicket 和 seatClass。seatPosition 为 window、aisle、middle 或 null，preferredCarriage 为正整数或 null，allowFallback 为布尔值。严禁 seatIDs。
- createTime、updatedAt、deadlineAt 都带时区。maxWaitMinutes 和 departureCutoffMinutes 为申请时的规则快照。lastAttemptAt 仅从未尝试时为 null。attemptCount、bypassCount 是非负整数，跳过时同步累加，兑现或永久失败时再增加一次尝试。lastFailureReason 为字符串。
- fulfilledOrderID 只有 FULFILLED 非空。正式订单键必须为 `fulfill-` 加候补编号。逐项匹配乘客、手机、创建与兑现时刻、全部段、席别和整数分报价，已改签时匹配首次出票快照，关联订单此后允许整单退票，不能再次兑现。

#### 事件与操作日志

- 事件保存 eventID、eventType、orderID、revision、createdAt、intervals。唯一事件编号等于该次退款或改签凭证号，事件时间等于成交时间。intervals 每项为 runID、fromIndex、toIndex、seatClass 和 releasedSeatIDs。按原订单段序及乘客序逐一比对。
- 日志保存 logID、operationTime、operationType、orderID、waitOrderID、description、result、revision。无关编号用空串，结果为布尔值。固定描述来自 OperationLogService，不写入乘客、手机号、请求键或异常原文。
- 操作码包括 BOOKING_SUCCESS、ORDER_CHANGED、REFUND_SUCCESS、WAITLIST_CREATED、WAITLIST_CANCELLED、WAITLIST_EXPIRED、WAITLIST_FULFILLED、WAITLIST_FAILED、WAITLIST_SKIPPED、INVENTORY_EVENT_PROCESSED。FAILED 和 SKIPPED 的 result 为 false。一次兑现通过一条同时关联两类编号的日志追溯。写入失败的事务不会留下成功日志。

### 发布和故障处理

- 只有在车次定义和每笔订单均通过校验、候选库存重建成功后，才允许发布。状态文件不保存另一份库存数组。v1 至 v3 不承载改签历史，v4 强制存在该数组。
- 购票、改签、退票、候补、兑现与重载使用同目录 `state.json.lock`。每次写入前校验 revision 和文件 SHA-256，车次定义也检查原文摘要。持锁实例采用 QSaveFile 先备份有效旧原文至 `backup/state.json`，再原子提交主文件。失败时正式管理器及主文件保持原状。备份本身可能已经刷新为未变的主文件版本。
- 主文件和备份均缺失时按首次启动处理。主文件缺失且备份有效时，冷启动验证备份、原子恢复主文件，并明确提示恢复版本。备份可能少最后一次成交，须核对最近订单。运行中主文件丢失或版本降低时保留旧内存、暂停交易。
- 主文件损坏时即使备份可读也暂停交易，并报告备份校验结果。先将问题文件另存，核对主文件与备份后再恢复，点击「系统信息 → 重新加载车次」。不可把错误文件改成空集合强行启动。
- 含订单或备份时，普通车次保存接口拒绝替换定义。手工维护车次时须保留历史运行实例、站点顺序和物理座位含义。此版本按 runID 和索引还原站点，不保存完整历史时刻表。
- 本地文件是明文，包含旅客姓名与手机号。请限制目录访问，课程演示仅使用虚构信息。本地锁约束协作实例，不能防止外部编辑器绕过锁直接覆盖文件。

### 课程演示

[课程设计测试数据](../data/demo/README.md) 包含原有 4 个运行实例及 5 趟新增接续列车。Qt 资源中的 `demo-orders.json` 采用v1 的 mode=demo 格式，用于实际演示兼容升级。单次演示在独立临时目录中创建车次与订单副本，产生的订单、备份和锁均限于该目录。正式数据目录从不自动导入样例。
