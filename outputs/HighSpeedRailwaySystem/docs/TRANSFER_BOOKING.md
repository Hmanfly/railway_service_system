# 从路线到整张联程车票 · v0.7.1

## 入口和数据契约

|入口|职责|
|---|---|
|[journey::fromRoute / validate](../src/services/JourneyRequest.cpp)|把整条 TransferRoute 冻结在 BookingRequest.selection，逐段提取 runID、站序、实际上车日、席别，校验连续性、次数、时间与原始整数分报价|
|[BookingService](../src/services/BookingService.cpp)|previewSeats 单段试配，previewBooking 生成完整确认稿，createBooking 锁内再计算|
|[BookingTransactionService](../src/services/BookingTransactionService.cpp)|append 组装一张正式订单，transact 负责公共的锁、重读、候选重建和提交|
|[WaitlistService](../src/services/WaitlistService.cpp)|复核全部行程、偏好、原价和期限，一次加入全局队列|
|[WaitlistFulfillmentService](../src/services/WaitlistFulfillmentService.cpp)|按队列顺序尝试全部段，一次提交本批兑现、日志和事件确认|
|[RefundService](../src/services/RefundService.cpp)|核验身份和全部区间归属，整单退款，生成包含全部行程的释放事件|

## 从预览到成交

```mermaid
flowchart TD
 A[路线快照与乘客名单] --> B[按段自动或手动试配]
 B --> C[整单预览与确认]
 C --> D[取得共享目录锁并重读]
 D --> E{已存在请求键}
 E -->|同一联程请求| F[返回原订单]
 E -->|不一致| G[拒绝且不写入]
 E -->|新请求| H{版本、摘要、库存和候补优先检查}
 H -->|未通过| G
 H -->|通过| I[再核价并在临时管理器逐段占座]
 I --> J{所有乘客和已确认内容一致}
 J -->|否| G
 J -->|是| K[一张订单和一条购票日志]
 K --> L[重放有效订单并校验候选状态]
 L --> M{备份与主文件原子提交成功}
 M -->|否| G
 M -->|是| N[交换内存并显示正式凭证]
```

1. 同一实例不能重复使用。不同运行实例可以有同名座位。对于乘客 i 和段 j，`passengerNames[i]` 的物理座位是 `(legs[j].runID, legs[j].seatIDs[i])`。金额为各段单人分价之和乘人数。
2. [逐段座位图](../src/ui/widgets/JourneySeatPicker.cpp)按真实车厢、排号和座位标签显示，候选状态只在表单中。手选顺序等于乘客顺序。服务统一校验座位、席别和位置约束，自动分配使用原邻座规则。只有显式允许才可放宽位置或车厢。可把偏好应用全程或单段重选。
3. plan 创建局部 TrainManager，逐次加入本段唯一运行实例并暂存分配。任何一段失败直接丢弃整个临时集合。正式提交重算时间和方案，比对乘客及偏好摘要、版本、运行实例、区间、金额和每个座位。已选座被占用会要求重选。时刻或价格已变则回到查询，重新选择和确认。
4. 一次 append 只产生一个 orderID，expectedLegCount 等于实际段数。主文件提交前，正式内存始终保持原状态。重放已提交的同一联程请求无需再占座。相同键指向不同乘客、区间、席别、日期或报价时拒绝。保留旧式单段请求的 DuplicateRequest 返回约定。
5. [联程凭证](../src/ui/dialogs/JourneyTicket.cpp)从正式订单读取座位、票号、金额和时间，点击每段可收起和展开。历史页按已兑现候补关联号推导来源，显示等待和全程时间。只提供本地课程模拟凭证。

## 候补与退票

```mermaid
flowchart LR
 A[任一段暂时不满足] --> B[整单入队且不占座]
 B --> C[退票事件或启动补扫]
 C --> D{到期或原报价失效}
 D -->|是| E[终止并记录原因]
 D -->|否| F{全部乘客全部段可分配}
 F -->|否| G[保留序号并继续下一笔]
 F -->|是| H[单张正式订单与兑现关联]
 H --> I[提交事件确认与日志]
 G --> I
```

例如海岬至云岭北三段初始余票为 10、0、10。候补只存需求。提前扣掉两端会挤占其他可售座位，仍无法交付完整行程。退票后先按原序号整单试配。可满足时才在候选库存上统一占用。直接购票在锁内遇到待办事件且仍有活动候补时返回稍后重试，详见[调度与竞争](TRANSACTIONAL_OUTBOX.md)。

退票产生一个含全部释放区间的事件。重启先读物理定义，再重放所有有效订单，已退款订单只核验引用。候补历史、事件编号和日志共同校验后发布。缺段或冲突会阻止恢复，不能展示虚假的空闲库存。演示数据与本机业务目录分开。

[演示步骤](../data/demo/README.md) · [联程购票测试](../tests/test_transferbookingui.cpp)
