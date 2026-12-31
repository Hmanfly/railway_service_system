# v1.2.2 应用与模拟数据

程序从 [main.cpp](../main.cpp) 进入 [PassengerWindow](../src/ui/PassengerWindow.cpp)。默认启动读取记住的工作区，首次使用内置线路时由 [PracticeSchedule](../src/infrastructure/PracticeSchedule.cpp) 补充排班，[PracticePassengers](../src/infrastructure/PracticePassengers.cpp) 通过票务事务生成模拟订单和候补。

[根目录的模拟数据](../模拟数据/)是可复制的初始快照。启动时通过 `--practice-dir` 选择其副本，独立于编入应用的 [线路模板](../data/demo/course.qrc)。普通目录走 `--data-dir`，不自动添加模拟订单。见[数据与启动方式](../README.md#使用模拟数据)。

下文按版本记录各模块的设计演进。

---

# v1.2.0 旅客窗口和后台会话

- main.cpp 只创建 PassengerWindow。TicketPage 共享站点、日期、人数与席别，修改输入即撤下旧结果。直达截止过滤使用 TrainSearchService 的附加条件，中转在 DFS 收集阶段排除单段路线，均早于限制返回条数。改签继续比较全部可行路线。
- 旅客侧凭 PassengerLookup 的手机号和姓名或对应单号，向现有服务取得该号码的记录后逐笔匹配。构造订单和候补窗口时绑定查询范围，刷新、筛选与兑现跳转沿用限制。查询页不提供后台快捷入口和全局推送。
- 本机 AdminAccount 采用 Qt Network 的 QPasswordDigestor 在本地执行 PBKDF2-HMAC-SHA256，随机盐 16 字节，600000 次迭代，输出 32 字节。凭据文件 schemaVersion 1。创建时在 QLockFile 内复核文件不存在，再以仅所有者读写权限通过 QSaveFile 提交。损坏的文件拒绝登录和重建。无网络请求。票务 JSON 格式不变。
- 通过 OperationsAccess 登录后才创建 MainWindow 的管理工作区。退出销毁窗口，不保留登录标记。目录切换在结束管理对话框后交给主事件循环，下一次仍需登录。权限边界和首次设置见 [使用指南](WORKSPACE.md)。

---

# v1.1.0 桌面工作区

main.cpp 选择目录并按工作区分别构造控制器。切换时结束旧会话的事件循环，先销毁旧窗口和控制器，再构造新会话。普通模式与持久练习区仍使用 v4 本地状态，数据目录隔离。旧演示继续采用独立临时目录。

PracticeSchedule 只读取静态模板，将日期按日平移并镜像生成反向班次。每个运行实例使用独立的日期编号，借助 TrainAdminService 的预览、文件锁、备份、库存重放和原子提交写入计划。首次创建不生成票务交易，追加需用户确认。

Workspace 将业务页置于同一主窗口。SeatBoard 展示通过库存投影取得的区间矩阵。DirectOffer 将准确的运行实例和区间转换为单段路线，复用已有图形选座、报价、候补和事务服务。离开页面不释放正式订单或改变调度器。

# 当前架构与界面设计

## 第八阶段 A · 运行计划与全局联动

MainWindow 按业务上下文开放维护、查询和数据恢复入口。TrainManagementPage、TrainEditorDialog 只收集值对象，TrainAdminService 调用 JsonDataStore 与 StateDataStore 的现有解码和库存恢复。静态写入与票务共用 state.json.lock，提交点分别在各自主文件，日志副本独立追补。BackupService 的手动快照在同一目录锁下校验、生成和恢复。

票务发布通过修订观察及原有候补通知联动。静态维护不会改变票务修订，故另发 plansChanged。窗体重建车次选项，查询重新生成快照，统计丢弃旧代任务。独立实例在读写时检查两份摘要。设置按新请求生效，已有候补保留原截止。详见[维护设计](TRAIN_ADMIN_DESIGN.md)和[管理界面测试](../tests/test_adminui.cpp)。以下各阶段段落记录当时的边界。

## 第七阶段 B · 只读统计

业务控制器在主线程取同一修订值快照，StatisticsService 在后台聚合，StatisticsPage 接收与当前筛选和修订匹配的结果。DashboardPage 使用轻量概览。服务层负责验证、时间口径、计数、整数分和排行。界面层只负责值格式、坐标、命中测试与钻取。StatisticsCsv 独立执行聚合报表写入。候补、购票、改签及退票的事务链没有加入任何统计写操作。

[数据流图及演示](STATISTICS_DESIGN.md) · [范围和公式](STATISTICS_METRICS.md) · [快照入口](../include/infrastructure/ApplicationController.h) · [聚合入口](../src/services/StatisticsReport.cpp) · [图表](../include/ui/widgets/StatisticsChart.h)

## 第七阶段 A · 整单改签

- 控制器工厂 `changes()` 共享现有 BookingState、时钟、设置、状态库和库存释放信号。`OrdersDialog` 只读取资格和历史。`TransferSearchDialog` 在改签模式锁定人数，v0.9.1 允许明确解锁起终站，后台读取候选快照。`JourneySeatPicker` 在改签模式使用 seatView，普通购票路径不变。
- [ChangeService](../include/services/ChangeService.h) 按职责拆分为资格和临时库存、试配、预览、结算和事务五个实现文件。BookingService 仅向受控服务开放内部 plan，事务协调器增加按历史键重放的回调，不暴露正式写权限。公开购票和退票接口保持不变。
- Order.changeHistory 沿用原有容器，完整快照、差额与结算状态由 ChangeRecord 承载。OrderRules 和 ChangeRules 校验订单内部链，ActivityRules 检查跨订单、请求、候补、事件和日志约束。InventoryRecoveryService 仅重放当前有效段。ChangeJson 负责旧时刻表独立的编解码。
- [事务流程](CHANGE_DESIGN.md)中的报价、结算、提交和通知各有边界。ChangeDialog 的成功页兼作凭证。历史回看使用同一双栏组件，所有字段均来自确认预览或已提交记录。

## 编译边界

|目标|依赖|职责|
|---|---|---|
|rail_models|Qt Core|业务值对象、乘车边时间差|
|rail_structures|C++17|只含模板，节点均为容器的私有类型|
|rail_graph|rail_models、rail_structures|StationGraph、正反向邻接链与可达下界|
|rail_managers|rail_models、rail_structures|车次、订单和候补集合、SeatAllocator、只读库存投影|
|rail_inventory|rail_managers|OrderRules 的金额、乘客、段数与时间规则，InventoryRecoveryService 重放、截止和日志服务|
|rail_storage|rail_inventory|JsonDataStore、StateDataStore、日志副本及内部 JSON 映射，校验动态文件前调用统一恢复服务|
|rail_services|rail_storage、rail_graph|GraphBuilder、TransferSearchService、直达查询、票务事务、运行计划维护、候补与统计|
|rail_controller|rail_services、rail_storage|注入目录、时钟、文件工厂，协调启动、备份恢复、调度、重载与演示|
|rail_ui|rail_controller、Qt Widgets、Qt Svg、Qt Concurrent|主窗口、查询、换乘卡片和时间轴、库存矩阵、五步购票、三步退票、候补、改签、统计、维护、日志及历史详情|
|AuroraRail|rail_ui|命令行目录、控制器、主题与事件循环|
|69 个 Qt Test 可执行程序|对应库与 Qt Test|原 61 组、8 个新测试组，另扩展既有改签及购票界面断言|

## 第六阶段 B · 只读快照与整单交易

```text
TransferSearchDialog → ApplicationController.transferSnapshot → 独立车次、时钟、修订和设置
  QtConcurrent → GraphBuilder → 反向 BFS → DFS → 归并 → 取 K → QFutureWatcher
  ├─ 方案对比、RouteTimeline 和 JourneyScale
  ├─ BookingDialog → JourneySeatPicker → BookingService → append
  └─ WaitRequestDialog → WaitlistService → LinkedQueue → WaitlistFulfillmentService
         直购、退票、候补和扫描共用 BookingTransactionService.transact
         → 候选重放 → 原子文件提交 → 内存交换 → 联程车票、订单记录、候补中心
```

只读构造函数保留查询能力，可写控制器增加交易入口。搜索线程没有管理器或控件指针。查询令牌和控制器修订决定是否采纳结果。选择方案传完整值对象，模态窗口不保存卡片地址。直购与候补共用 JourneyRequest 规则，候补入队只保存需求。状态版本为 3，所有写操作遵守相同的文件锁和快照检查。更多细节见[联程架构](TRANSFER_BOOKING.md)。

参见[邻接表设计](GRAPH_DESIGN.md)和[路径搜索说明](TRANSFER_SEARCH.md)。

## 启动、查询与提交

```text
main → ApplicationController.initialize()
        ├─ JsonDataStore.loadSettings()
        └─ BookingTransactionService.restore() → 目录锁
             ├─ JsonDataStore.loadTrains() → 车次与摘要
             └─ StateDataStore.load() → prepare() → InventoryRecoveryService
                                                  → BookingState.swap()
首页 → 直达查询 → TrainSearchService → SeatAllocator → 稳定归并 → 截取
              ├─ 区间矩阵 → SeatAllocator.inspect()
              └─ BookingDialog → BookingService.previewBooking()
                               → BookingService.createBooking()
                               → BookingTransactionService.append()
                               → 完整重放 → 原子保存 → 无失败交换 → 购票回执
首页或查询 → OrdersDialog → BookingService.getBookingHistory() / describe()
                        └→ RefundDialog → RefundService.previewRefund() → 只读双矩阵
                                       → RefundService.refundOrder()
                                       → BookingTransactionService.transact()
                                       → 发布后通知 → 退票凭证 → 刷新订单与余票
```

- BookingState 持有订单与车次管理器、revision、下一序号和两个文件摘要。StateData 是读写过程使用的短期值集合。正式订单保存在原单链表中，不维护第二套可修改库存。TrainManager 的引用检查捕获候选订单的运行编号集合，连历史行程也可追溯。
- ApplicationController 以目录、可注入的时钟和临时文件工厂构造服务。bookings() 返回绑定本控制器的短期服务，生命周期不能超过控制器。构造演示控制器时使用独立 QTemporaryDir、打包的只读初始文件和有标记的模拟时间。窗口关闭后删除该临时目录。
- BookingService 接收包含一段或多段的 BookingRequest，按实际乘车日和截止条件预览。SeatPreference 已持有席别，ticketCount 已记录人数，避免重复字段。相同乘客索引关联每段的 seatIDs。预览只保留版本、逐段座位与票价、偏好说明和合计。确认时在锁内重新分配，核对用户看到的方案。详见[算法](ALGORITHM.md)。
- BookingTransactionService 串行化协作进程。磁盘提交之前完整准备两条候选链，并使用编译期 static_assert 检查两管理器及输出订单均可无异常交换。文件成功后不再执行可能失败的管理器插入。进程若在此时中断，下次以订单文件重放。
- 状态读写仅通过 StateDataStore 及内部 StateJson、JsonFile 执行。主文件损坏、备份异常、库存冲突和版本异常均明确提示，重载失败保留此前快照并暂停交易。独立设置的读写不改变订单和车次。
- 主窗口只协调导航和状态。直达查询保留接收 const 控制器的只读入口，可写构造路径开放购票。界面显示预览、已提交订单及 LegInfo 的物理属性，不能传入 ignoreOrderID。输入变化清除旧错误。提交期间禁用确认按钮，完成或关闭后重查余票。订单页左侧显示筛选结果，右侧按段显示起止时间、席别、单价、乘客和座位。
- 搜索的 IntervalFilter 仍为附加约束，不能绕过默认余票筛选。控制器仅在全部结果稳定排序后截取。单独创建无控制器的窗口维持原有纯界面测试能力。

## 第五阶段 A · 退票边界

- [RefundService](../include/services/RefundService.h) 由控制器的 `refunds()` 构造，与购票共用 BookingState、StateDataStore、启动状态与时钟。服务只在控制器存活期内使用。正式时间来自系统，演示使用独立模拟时间，测试可注入毫秒级时钟。
- `validateRefundRequest` 和 `previewRefund` 仅使用副本。RefundRequest 包含订单号、联系手机号和本次退票请求键。服务按原单生成候选，回传原始订单、退款金额、每段前后矩阵、释放格数和可退原因。身份不匹配会清空预览输出。`findRefundRecord` 要求订单号与手机号均匹配，旧版无凭证记录返回空值。
- `refundOrder` 在锁内重读，按首段实际上车站确认还未发车。传入确认信息时绑定原订单号、请求键、revision 与两个文件摘要。席别、车次、票价、人数和座位均取自已保存订单。RefundResult 区分首次成功、同请求重试及失败，附 ServiceResult 说明。
- [BookingTransactionService](../src/services/BookingTransactionService.cpp) 保留原类名及 `append` 入口。私有 `transact` 统一取得 `state.json.lock`、读取和重建最新状态、检查重复与过期、生成下一版快照、全量校验、备份并原子保存。受控回调仅接收只读原状态与临时数据。购票追加并递增序号，退票更新原位置并保留序号。详情见[算法与失败处理](ALGORITHM.md)。
- 组装时先调用 `setInventoryChangeListener`，再取得退票服务。一次新退票提交且解锁后发布一条 InventoryChangeEvent，携带 WholeOrderRefund 类型、订单号、修订号、业务时间，以及每段运行实例、起止索引、席别与座位 ID。预览、失败、幂等重试均不通知。监听器异常只影响提示。通知只用于唤醒。释放事件已在退票事务内持久化。
- [OrdersDialog](../src/ui/dialogs/OrdersDialog.cpp) 对列表和详情手机脱敏，原手机号仍可精确检索。可退性来自服务，发车时定时复核。RefundDialog 再次要求手动核验手机号，随后可切换全部行程和预计库存，勾选整单确认才可提交。IntervalStrip 和 [InventoryMatrix](../src/ui/widgets/InventoryMatrix.cpp) 同时用于原库存窗口及退票流程。颜色叠加“待释放”“预计空闲”“已释放”文字。成功页重新向控制器获取库存，动画仅呈现已提交结果。退出时刷新列表、保留可见的选中订单并重新查询直达余票。
- v1 兼容及退款凭证约束见[状态文件格式](DATA_FORMAT.md)。单线程控制器负责内存串行修改，多个进程使用协作锁。事件由控制器调度消费。

## 库存接口与所有权

- `Seat::occupiedByOrderID` 仍是运行时唯一的逐格占用数组。`SeatAllocator` 为无状态管理类。initializeInventory 初始化新定义，isSeatAvailable、countAvailableSeats 和 findAvailableSeats 只读，allocateSeats 生成 SeatAllocationPlan，validateSeatSelection 复核硬条件。
- reserveSeats 与 releaseSeats 接受管理器、一个或多个方案及订单号。私有 stage 只改候选快照。TrainManager 的私有 publishInventory 仅对 SeatAllocator 和 InventoryRecoveryService 开放，保留管理器节点、顺序和引用检查回调。所有写入限定在同一线程串行执行。
- 管理器原公开签名不变。updateTrain 拒绝修改被订单历史引用的车次、已有占用的记录或借普通编辑注入占用。removeTrain 也拒绝删除有占用的运行实例。保护旧车次副本不会抹掉刚提交的订单。
- Recovery 接收完整正式订单集，构造全空候选库存，逐段复用 stage。只在全量成功后一次发布。OrderStatus 在原两项后新增 CANCELLED，原值保持不变。WaitOrder 无进入此服务的通道。
- 界面仅接收 TrainSearchResult 和 SeatInventoryView 等投影。投影将订单号映射为表内局部整数，正数代表占用，0 代表空闲。ignoreOrderID 仅用于服务侧单座可用性预检，查询表单、提交与释放接口均不接受此参数。

## 容器和管理接口

- 单链表 find 接收谓词并返回首个命中元素的借用指针，未找到时为空。remove 删除第一个相等值，removeIf 删除全部满足条件的值并返回数量。mergeSort 默认升序，也接受严格弱序比较器。
- 队首 front 返回借用指针，dequeue 返回 std::optional。空队列分别返回 nullptr 和 std::nullopt。对编号队列调用 removeByID(id)，对候补记录调用 removeByID(id, &WaitOrder::waitID)，由调用方指定编号字段。
- 两个容器都通过 forEach 原序遍历。访问者可修改非 const 容器的元素。在遍历、比较或筛选时不得从回调改动集合结构。删除、清空或销毁后不再使用对应的借用指针。
- 写操作统一返回 ServiceResult。ok() 表示成功。管理器保留 InvalidID、DuplicateID、NotFound、InUse。存储和查询扩展 InvalidData、UnsupportedVersion、ReadError、WriteError、InvalidQuery，库存模块新增 InvalidInterval、InsufficientSeats、SeatConflict 和 InventoryUnavailable，交易增加 Locked、StaleState、DuplicateRequest 和 CutoffPassed，提供中文原因。用非空且非纯空白的主键精确匹配，不做格式归一化。存储层在读写边界检查完整车次字段。

|管理器|调用|结果|
|---|---|---|
|TrainManager|addTrain、updateTrain、removeTrain|用 runID 查重、原地更新、删除|
|TrainManager|findTrain|按 runID 返回可选车次副本|
|TrainManager|findTrainByNumber、getAllTrains、getTrainCount|车次号和始发日全部匹配项、全集、数量|
|OrderManager|addOrder、updateOrder|按 orderID 查重、原位更新。无删除接口|
|OrderManager|findOrder|按 orderID 返回可选订单副本|
|OrderManager|findByPhone、getAllOrders、getOrderCount|手机号全部匹配项、全集、数量，含历史状态|

两个管理器的批量返回均为按插入顺序生成的 QVector 快照，内部权威集合始终为单链表。更新以传入记录自带的 ID 定位并替换完整值，调用方应基于查询副本保留仍需要的历史字段。未找到时不插入。

独立使用 TrainManager 时无外部引用源。与订单和候补共同使用时，组装层须在构造时传入 UsageCheck。若给定 runID 仍被引用，removeTrain 返回 InUse，车次保持原样。当前已用真实内存集合在测试中验证该接口，正式订单与候补均已接入引用检查。

## 设计系统

- 颜色、间距、圆角、阴影及动效常量定义在 include/ui/DesignTokens.h。Theme.cpp 将常量送入 resources/styles/aurora.qss，应用 Fusion 样式，并在已安装字体中优先选择苹方、微软雅黑或思源黑体。
- 暗色主背景、侧栏、内容面板逐层提亮。青色突出当前页和主操作。禁用入口提供提示，整组尚未开放时显示锁图标。系统状态与数据可用性分开表达。
- 4 像素为间距基准，卡片间距 16，面板圆角 16，控件圆角 10。侧栏过渡为 240 毫秒，可在设置中关闭。缩放时由布局重新分配空间。
- 图标、应用标识与高铁插画均为项目内资源。Banner 使用 QPainter 和 QSvgRenderer 裁剪绘制品牌背景，未模拟实时线路图。六个指标仅显示标题、单位及缺失标识。
- 增加页面时应先完成对应服务和测试，再注册页面、连接信号并开放入口。不要把结构操作、库存或文件写入放到界面槽函数中。

## 第五阶段 B · 调度和提交路径

```text
ApplicationController.initialize → restore → processWaitlist(true)
唯一业务 QTimer → processWaitlist(false) → DeadlineService → WaitlistFulfillmentService
查询 → WaitRequestDialog → WaitlistService → BookingTransactionService.transact
整单退票 → RefundService → 同一 transact 内写入退款、释放事件和日志
一次调度 → 同一 transact 内重读、过期、整单分配、正式出票、事件确认、重建库存
        → QSaveFile 提交 → noexcept 交换 → waitlistChanged → 队列、凭证、余票和日志
```

- BookingState 组合 TrainManager、OrderManager、WaitlistManager、TicketJournal 和摘要。nextState 克隆包括全部候补历史、待办和日志的候选。候补永不直接占用正式座位。共享事务是唯一写入口，预览不会产生事件。
- 车次与正式订单共用原有接口。BookingService.checkLeg 与 makeOrder 提取自上一版的购票流程，供指定行程候补和正式出票共用。ApplicationController 现为 QObject，由它持有唯一业务定时器，演示工厂通过 C++17 直接返回新对象。每个演示控制器具有单独的时钟、目录与定时器。
- StateJson 将 v3 增量字段交给 ActivityJson，ActivityRules 核对报价、关联、时刻、事件及日志。WaitlistManager 用原 LinkedQueue 管理活动记录，SinglyLinkedList 保留历史。结构与恢复原理见 [WAITLIST_DESIGN](WAITLIST_DESIGN.md)。
- WaitQueueStrip 只回放已确认的 ScanReport。WaitlistDialog 的倒计时与 [DeadlineService](DEADLINE_DESIGN.md) 分开。OperationLogsDialog 只从 OperationLogService 获取查询副本。日志与 [持久化事件](TRANSACTIONAL_OUTBOX.md) 同存于主文件。
