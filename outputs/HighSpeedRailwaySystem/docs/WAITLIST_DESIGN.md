# 候补队列与自动出票 · v0.7.1

## 整条路线入队

「含候补路线」标示每一段真实余票。选中后固定所有段，逐段填写软偏好，核对原价和截止。即使普通余票充足，严格的位置或车厢偏好暂时无法满足时也可入队。候补不接受指定座位号。全程只有一个 waitID、一份名单、一个序号和一个期限。截止取创建时间加最长等待和首段发车减截止提前量中的较早者。

界面仅按当前库存预览各段。未全部满足时不锁任何座位，后续请求仍可使用已有库存。到期、取消和时刻或原价永久失效会结束候补。临时短缺保留原位。全部满足时同批产生正式订单、兑现关联和日志，确认释放事件，重启不会二次出票。详见[联程事务](TRANSFER_BOOKING.md)与[竞争策略](TRANSACTIONAL_OUTBOX.md)。

## 从查询到入队

在「直达查询」勾选「完整时刻」，选中余票不足的车次点「申请候补」。已有余票时可通过「候补 / 续程」指定位置偏好或后续行程。首段来自用户选中的查询行，后续每段由用户手工选择下一站、实际乘车日、席别和运行实例，再点「添加此段」。控件从上一段终点发起直达查询并排除时间倒置项。它不枚举换乘路线。按当前设置的直达结果上限取候选。

[WaitlistService](../src/services/WaitlistService.cpp) 使用 BookingRequest，校验姓名、电话、人数、幂等键和全部 BookingLeg。每段通过 BookingService.checkLeg、orders::sumFare 和 SeatAllocator.allocateSeats 试算。检查本站上车日、方向、前段终点与后段起点相同、到达不晚于下一段发车。同时核对最短间隔、换乘次数、沿途站与运行实例不重复。只有完整整单暂时分配不出时可以加入。全程可买时引导直接购票。实际提交重新核对用户已确认的乘客、报价、时刻、偏好和截止规则，按实际创建时刻计算最终期限。

## 为什么分开保存提交序号和队列位置

[WaitOrder](../include/models/WaitOrder.h) 沿用 waitID、deadline、requestedLegs。GraphEdge 保存运行实例、端点、完整时刻与单人报价，trainNumbers 同序保存车次编号。通过 appendLeg 和 preferenceAt 兼容首段 seatPreference，后续偏好按段取值。每段可指定席别、位置和车厢，放宽只适用于位置和车厢。名单顺序跨段不变。候补没有座位编号。

[WaitlistManager](../include/managers/WaitlistManager.h) 只把 WAITING 放在自写 LinkedQueue。尾部入队保持原提交顺序，front 和 rear 无需线性寻找。历史由自写 SinglyLinkedList 持有。sequenceNumber 使用可无损写入 Qt JSON 的正 qint64，全局递增，终态也不回收。队列位置从 1 开始，删除中间节点会缩短后面的排位，但不改原序号。显示的 # 是提交序号。

|操作|约束与结果|
|---|---|
|addWaitOrder / getNextSequenceNumber|核对唯一编号和下一个序号，溢出前拒绝。仅成功提交后正式推进。|
|findWaitOrder / findByPhone|从活动和历史取业务副本。|
|getWaitingOrders / getHistoryOrders / getAllOrders|复制值供扫描与展示，外部拿不到节点。|
|getQueuePosition / getWaitingCount|非活动返回位置 0，活动数由队列维护。|
|recordAttempt|未满足记一次尝试和一次跳过，保存原因、时刻，不改变位置。|
|cancelWaitOrder / markExpired / markFailed / markFulfilled|只接受活动项，先准备终态历史再以 waitID 摘链，无复活接口。|
|restore|全部记录先按序号做自写链表稳定归并，查重并校验上界，然后重建两种容器。失败保留原管理器。|

取消由服务在锁内核验候补编号和原手机号，达到期限后不能取消。已兑现按正式订单办理整单退票，原候补永久保持 FULFILLED。等待中、已取消、到期和失败永不参与正式库存重建。

## 一次调度如何保证公平与原子性

1. [截止服务](DEADLINE_DESIGN.md) 先移出到期记录，写候选日志。启动或有已提交事件时，按活动队列快照从早到晚扫描。每次按原序号尝试，采用 FIFO 优先的 first-fit，允许暂时无法整单满足的申请被越过。较大的请求可能长时间等待，跳过次数仅用于解释，不改变优先级。
2. [兑现服务](../src/services/WaitlistFulfillmentService.cpp) 复制锁内已重建的车次形成批内库存。每笔生成独立 Trial，核对所有段的车次、站点、时刻、席别和原报价。变化使报价失效时转 FAILED，提示重新提交。临时缺票仍要检查后续段是否已失效。
3. SeatAllocator 检查每个物理座位在整个左闭右开区间是否可用，并按席别和偏好规划。单段没凑齐所有人或最后一段缺票时丢弃本笔所有方案，保持 WAITING。不会有乘客只有半程车票。
4. 整单可行时用 BookingService.makeOrder 生成与普通购票相同的 ACTIVE 订单。按保存的各段整数分报价乘人数，统一检查溢出。订单键为 `fulfill-` 加候补编号。SeatAllocator.reserveSeats 一次复核并写入批内全部方案，下一笔立即看到已分配的占用。即使前两笔同时需要最后一个座位，也仅较早且满足全部条件的一笔可得。
5. 正式序号、订单、FULFILLED、fulfilledOrderID、成功日志及事件确认进入同一个候选。共享事务从全部有效订单重新推导库存。序号耗尽、候选冲突或保存失败均撤销整批，连跳过计数也不发布。[发件箱](TRANSACTIONAL_OUTBOX.md) 保留重试依据。
6. 控制器提交后才发布 ScanReport。界面高亮待处理事件，按真实尝试回放每段需求、可用数、偏好说明和结果，结束后显示最新队列。关闭动画会直接显示提交结果。报告本身只在内存保存，重启通过候补历史、正式订单与日志恢复凭证。

## 课堂演示与追溯

[演示步骤](../data/demo/README.md) · [队列和兑现测试](../tests/test_fulfillment.cpp) · [复杂度](ALGORITHM.md)

以候补编号筛选日志，先找 WAITLIST_CREATED，再看跳过、到期、取消、失败或兑现。兑现日志同时携带正式票号，可据此继续查询正式订单及未来整单退票。原退票的 REFUND_SUCCESS 与 INVENTORY_EVENT_PROCESSED 可按原订单号追踪，后者与本批兑现共享修订号。日志是本地业务记录，没有外部防篡改保证。
