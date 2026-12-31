# 代码质量专项复核 · v0.9.1

审查覆盖 main.cpp 和 include、src 下共 185 份生产源文件与头文件。以文件职责、公开契约、调用点和 Qt 元对象为线索，检查构建登记、头保护、遗留调试输出和占位实现。可复查交付记录中的 quality.log、review.py 以及各组 Qt Test。检查脚本是候选问题清单，无法单凭符号次数判定死代码。

## 核心审查

|阅读对象|边界与不变量|处理及验证|
|---|---|---|
|SinglyLinkedList、LinkedQueue|唯一所有权，空尾、单节点及移动后状态；归并稳定|保留节点操作及现有注释。linkedlist、queue|
|StationGraph、GraphBuilder、TransferSearchService|整段边，共享车站，换乘深度与展示上限分开|保留反向下界和回溯。transfer_topk、graphbuilder|
|SeatAllocator、SeatSelection、InventoryRecoveryService|区间首含尾不含，邻座需真实排与列，历史订单不占座|复用 initializeInventory 和整单重建。seatallocator、inventoryrecovery|
|BookingService、BookingTransactionService、RefundService|重验报价与库存，同锁下唯一提交点|保持原事务顺序，交换后追加可追补副本。transaction、refundtransaction|
|WaitlistFulfillmentService、DeadlineService|序号决定扫描次序，失败不留部分占座，截止沿用申请快照|不改队列，设置区分新旧时限。deadline、fulfillment|
|ChangeService|新起讫需显式选定，同一批乘客，旧占用只在候选中释放|扩展请求摘要和历史链检查。change、changestate|
|StatisticsService|日期口径、整数分、跨版异步回包|合并两处运行实例填充，计划变化重建筛选并换代。statisticsui|
|TrainAdminService|身份不可编辑，候选静态定义和正式占用分离|把引用索引、请求构造、事务、交换文件分开。trainreferences、trainimport、admintransaction|
|BackupService|归档清单与关联文件逐字核对，拒绝空状态重置|目录发布、预览、二次校验和文件提交分别处理。backup|

## 已做的局部调整

- 控制器观察票务修订，车次变更单独通知。重复通知曾导致候补倒计时控件在同一修订被替换，现由窗口核对展示版本。关闭窗口由 Qt 断开接收端。
- 编辑器记录打开时的计划摘要，预览另绑定完整请求。缩小管理员对管理器的依赖，表格使用值副本。移除未走通的维护枚举分支。已成交改签前段与待处理事件也参加管理器移除约束。
- 使用既有角色和全局主题统一选项卡。全局主题以外仅时间轴有两处按段动态着色，颜色来自设计令牌。保留动态槽、资源别名和旧版状态解码。无独立座位上下文的入口在运行版隐藏。
- 线路编辑、编组和确认预览分职责。较长窗口构造负责控件排列和连接，算法留在服务。保留完整 DFS 和事务控制流，避免拆散回溯及提交边界。

- 桌面验收发现经营演示与课程演示共用固定日期标题。BookingDialog 改读当前会话的 now()，以 AdminUi::overview 和 BookingUiTest::checkout 分别校验经营、课程和本地模式。

## 边界

本次源码检查及运行覆盖不能证明不存在死代码、竞态或资源泄漏。大量订单重放仍受链表定位成本影响。维护、备份及日志副本为同步本地操作，适用于课程数据量。已在可见桌面复核主窗口缩放。下一步评估高 DPI 和大文件交互延迟。
