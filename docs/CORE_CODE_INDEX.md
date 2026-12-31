# 核心代码索引 · v1.0.0

n 为链长，T 为车次，N 为订单，S 为单车物理座位数，d 为站数或所查区间长度，P 为人数，L 为行程段上限，V 与 E 为图的顶点及边数，b 为最大出度。B 为文件字节数，C 为所有区间格数，H 为记录及段数，W 为候补数，K 为排序项。复杂度忽略固定长度值的复制，候选状态的复杂度已单列。

## 1. 单链表节点

`SinglyLinkedList<T>::Node` 位于 [include/structures/SinglyLinkedList.h 第 13 行](../include/structures/SinglyLinkedList.h#L13)。

**输入与输出**　T 值与下一个节点 → 独占链节点

值与 unique_ptr 后继同属节点。容器的尾指针只观察，不能拥有节点。

**复杂度**　时间 O(1) 单节点，空间 O(n) 链。

**用途**　车次与订单管理。

## 2. 头插与尾插

`SinglyLinkedList::pushFront / pushBack` 位于 [include/structures/SinglyLinkedList.h 第 42 行](../include/structures/SinglyLinkedList.h#L42)。

**输入与输出**　待插入值 → 更新长度和首尾指针

头插接回旧头，空链的头尾同指新节点。尾插从尾指针接入，无须遍历。

**复杂度**　时间 O(1) 指针操作，空间 O(1) 新节点。

**用途**　增添车次和票务记录。

## 3. 删除及查找

`SinglyLinkedList::find / eraseMatching` 位于 [include/structures/SinglyLinkedList.h 第 64 行](../include/structures/SinglyLinkedList.h#L64)。

**输入与输出**　谓词或目标 → 指向值的观察指针或删除计数

顺序扫描。删除在拥有当前节点的链接上移接下一节点，删尾时尾指向前驱。

**复杂度**　时间 O(n)，空间 O(1) 辅助。

**用途**　按 runID、订单号或其他条件定位。

## 4. 链式队列

`LinkedQueue::enqueue / dequeue` 位于 [include/structures/LinkedQueue.h 第 50 行](../include/structures/LinkedQueue.h#L50)。

**输入与输出**　等待值 → 尾插，出队返回队首值或空

尾部入队，头部出队。弹出最后一个元素后清空尾指针。

**复杂度**　时间 O(1) 基本操作，空间 O(n) 节点。

**用途**　候补排序及图的 BFS。

## 5. 链表归并

`SinglyLinkedList::sortChain / mergeSorted` 位于 [include/structures/SinglyLinkedList.h 第 192 行](../include/structures/SinglyLinkedList.h#L192)。

**输入与输出**　链与比较器 → 原节点稳定重排

断开为两半递归排序。相等时保留左链在前。比较异常时重新挂接未合并的子链。

**复杂度**　时间 O(n log n)，空间 O(log n) 栈。

**用途**　直达排序、联程排序及排行榜。

## 6. 车次管理

`TrainManager::addTrain` 位于 [src/managers/TrainManager.cpp 第 22 行](../src/managers/TrainManager.cpp#L22)。

**输入与输出**　带完整运行定义的 Train → 校验、查重、发布至链表

runID 标识运行实例，车次号可跨日重复。查找与修改走受控值接口。

**复杂度**　时间 O(T) 查重加定义校验，空间 O(1) 节点加实体内容。

**用途**　查询、编辑与恢复同一运行实例。

## 7. 订单管理

`OrderManager::addOrder` 位于 [src/managers/OrderManager.cpp 第 16 行](../src/managers/OrderManager.cpp#L16)。

**输入与输出**　Order 值 → 查重并保存，失败返回状态

订单编号唯一。手机号查找收集符合条件的多笔订单，保留历史。

**复杂度**　时间 O(N) 查重，空间 O(1) 节点加实体内容。

**用途**　购票历史、手机号检索与退票。

## 8. 物理座位区间

`Seat::occupiedByOrderID` 位于 [include/models/Seat.h 第 11 行](../include/models/Seat.h#L11)。

**输入与输出**　n 个站点 → 每席 n−1 格

从 i 上车到 j 下车占用 [i,j)。每格存有效订单归属或空。

**复杂度**　时间 O(1) 单格访问，空间 O(Sd) 单车库存。

**用途**　相邻区间复用同一张物理席位。

## 9. 冲突检查

`SeatAllocator::isSeatAvailable` 位于 [src/managers/SeatAllocator.cpp 第 87 行](../src/managers/SeatAllocator.cpp#L87)。

**输入与输出**　座位、索引半开区间 → 可用或冲突

拒绝越界与空区间。遍历所需每一格。仅受控预检可忽略指定旧单。

**复杂度**　时间 O(d)，空间 O(1)。

**用途**　避免重复售卖及核对改签复用。

## 10. 全段实际余票

`SeatAllocator::countAvailableSeats` 位于 [src/managers/SeatAllocator.cpp 第 115 行](../src/managers/SeatAllocator.cpp#L115)。

**输入与输出**　运行实例、区间、席别 → 区间余票

按座位逐条检查连续空闲。各区间都有一个空座时，空座可能属于不同物理座位。

**复杂度**　时间 O(Sd)，空间 O(1) 计数辅助。

**用途**　直达过滤、联程瓶颈和库存面板。

## 11. 分配与选座

`SeatAllocator::allocateSeats / validateSeatSelection` 位于 [src/managers/SeatSelection.cpp 第 151 行](../src/managers/SeatSelection.cpp#L151)。

**输入与输出**　请求、库存和偏好 → 完整座位方案

先检查席别与连续空闲，再按实际排号、列及通道求邻座。手选同样经过统一校验。

**复杂度**　时间 O(Sd+S log S+SP) 保守估计，空间 O(S+P) 候选与方案。

**用途**　预览自动座位和保护手动选择。

## 12. 邻接表构建

`GraphBuilder::build` 位于 [src/services/GraphBuilder.cpp 第 42 行](../src/services/GraphBuilder.cpp#L42)。

**输入与输出**　当前车次与席别 → 正反向站点邻接表

对同一运行实例每对顺序合法站点建完整乘车边。经过中间站仍属于同一段。

**复杂度**　时间 O(Td²+F) 含边票价/库存检查成本 F，空间 O(V+E)。

**用途**　按站取可衔接列车和反向边。

## 13. DFS 与回溯

`RouteExplorer::visit` 位于 [src/services/TransferSearchService.cpp 第 156 行](../src/services/TransferSearchService.cpp#L156)。

**输入与输出**　当前站与搜索状态 → 候选行程

比较发车时刻、库存、重复运行实例和已访站。递归前压栈，回退后消除本支状态。

**复杂度**　时间 O(b^L) 最坏展开，单步另计校验，空间 O(L+R L) 栈和 R 条结果。

**用途**　枚举多次换乘与明确报告部分结果。

## 14. 反向 BFS

`StationGraph::minimumLegsTo` 位于 [src/structures/StationGraph.cpp 第 43 行](../src/structures/StationGraph.cpp#L43)。

**输入与输出**　目标站 → 各可达站的最少剩余乘车段数

沿反向边以链式队列逐层访问一次。忽略时间和库存只会降低下界。

**复杂度**　时间 O(V+E)，空间 O(V)。

**用途**　剩余段数超预算时安全剪枝。

## 15. 候补扫描

`scan / WaitlistFulfillmentService::process` 位于 [src/services/WaitlistFulfillmentService.cpp 第 118 行](../src/services/WaitlistFulfillmentService.cpp#L118)。

**输入与输出**　候选状态、释放事件、业务时钟 → 兑现及待处理状态

原提交序号逐项试配全部行程，不足时保留原位并继续尝试后项。成功一笔发布一整张订单。

**复杂度**　时间 O(W×A+R) 加事件处理，A 为单单试配，R 为恢复，空间 O(C+W+L P) 保守候选库存及记录。

**用途**　有限库存按序分配与异常恢复。

## 16. 候补截止

`DeadlineService::calculateDeadline` 位于 [src/services/DeadlineService.cpp 第 7 行](../src/services/DeadlineService.cpp#L7)。

**输入与输出**　创建、首段发车、两项设置 → 截止或拒绝

取创建时间加最长等待与发车减截止窗口的较早时刻，创建时保存快照。

**复杂度**　时间 O(1)，空间 O(1)。

**用途**　守住候补兑现截止与过期。

## 17. 购票事务

`BookingTransactionService::transact / append` 位于 [src/services/BookingTransactionService.cpp 第 134 行](../src/services/BookingTransactionService.cpp#L134)。

**输入与输出**　业务回调与幂等键 → 提交后的唯一订单状态

统一锁下复查摘要、修订和幂等键。QSaveFile 提交前保留正式状态，随后 noexcept 交换。

**复杂度**　时间 O(B+R+分配)，空间 O(B+C+N+W) 候选与原文。

**用途**　直达和多段购票共用提交点。

## 18. 退票事务

`RefundService::refundOrder / verifyRelease` 位于 [src/services/RefundService.cpp 第 168 行](../src/services/RefundService.cpp#L168)。

**输入与输出**　订单号与手机号、确认 → 退款、区间释放及事件

保留订单历史。按原归属计算预计释放，与完整重建结果对照。事件和退款同一提交。

**复杂度**　时间 O(B+R+LPd)，空间 O(B+C+N+W)。

**用途**　整单退票与候补唤醒。

## 19. 改签事务

`ChangeService::changeOrder` 位于 [src/services/ChangeTransaction.cpp 第 8 行](../src/services/ChangeTransaction.cpp#L8)。

**输入与输出**　确认方案与请求 → 同一订单的新行程及差额凭证

在候选库存释放旧单，逐段分配。比较座位及区间差集，仅对净释放生成事件。

**复杂度**　时间 O(B+R+分配+LP)，空间 O(B+C+N+W)。

**用途**　原座保护、连续改签和历史查询。

## 20. 库存恢复

`InventoryRecoveryService::recover` 位于 [src/services/InventoryRecoveryService.cpp 第 16 行](../src/services/InventoryRecoveryService.cpp#L16)。

**输入与输出**　真实定义及订单快照 → 经校验的管理器库存

先恢复合法定义，按有效订单逐段重放，拒绝重复占用。退票、取消记录不占席位。

**复杂度**　时间 O(C+HLPd+查重) 保守上界，空间 O(C+H)。

**用途**　冷启动、事务候选及备份复验。

## 21. 资金与区间客座率

`financial / InventoryStatistics.cpp::inventory` 位于 [src/services/FinancialStatistics.cpp 第 69 行](../src/services/FinancialStatistics.cpp#L69)。

**输入与输出**　同修订快照和筛选 → 净额、泊位格统计等报表

整数分计销售、补款、退差和退款。客座率为占用格总数除以容量格总数。未知来源与缺凭证单列。

**复杂度**　时间 O(H log H+C+K log K) 保守含分桶、校验与排名，空间 O(H+C+K)。

**用途**　经营趋势、热力图和 CSV。
