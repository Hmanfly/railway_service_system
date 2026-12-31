# 工程文件索引

从[项目结构说明](../项目结构说明.md)查看目录及 CMake 目标，从[代码说明](../代码说明.md)按业务查源码。工程入口是根目录的 [CMakeLists.txt](../CMakeLists.txt) 和 [main.cpp](../main.cpp)。[模拟数据](../模拟数据/)与 [src](../src/) 并列，[编译资源](../data/demo/)留在 `data/demo/`。

以下按版本记录文件变更。其中部分历史验收资料仅在本地归档中保留。

---

# v1.2.2 模拟旅客与候补

- 新增 `src/infrastructure/PracticePassengers.cpp` 和 `tests/test_december.cpp`。
- 调整 `main.cpp`、`include/infrastructure/ApplicationController.h`、`src/infrastructure/PracticeSchedule.cpp`，仅由内置线路启动流程补充日历及旅客。
- 调整 `include/services/` 下的 BookingService、BookingTransactionService、WaitlistService 头文件和 `src/services/` 下后两项的实现，共用出票、候补入队与日志写入步骤。
- 更新根目录和 tests 下的 CMakeLists.txt、README.md 及 docs 下的 WORKSPACE、PLAN、FILES、TEST_PLAN。

---

# v1.2.1 首页和界面动效

- 新增 `src/ui/widgets/BannerLights.cpp`，绘制极光、星光、车灯和轨道光带。
- 修改 `include/ui/PassengerWindow.h`、`src/ui/PassengerWindow.cpp`、`include/ui/pages/TicketPage.h`、`src/ui/pages/TicketPage.cpp`，连接首页、结果和订单导航，保留表单输入。
- 修改 `include/ui/widgets/Banner.h`、`src/ui/widgets/Banner.cpp`、`src/ui/dialogs/SettingsDialog.cpp`、`resources/styles/aurora.qss`，管理缓存、刷新和设置。
- 更新 `CMakeLists.txt`、`tests/test_passenger.cpp`、`README.md` 和 docs 下的 WORKSPACE、PLAN、FILES、TEST_PLAN。

---

# v1.2.0 文件变更

## 新增

- `include/infrastructure/AdminAccount.h`
- `include/services/PassengerLookup.h`
- `include/ui/PassengerWindow.h`
- `include/ui/pages/TicketPage.h`
- `src/infrastructure/AdminAccount.cpp`
- `src/ui/OperationsAccess.cpp`
- `src/ui/PassengerWindow.cpp`
- `src/ui/pages/TicketPage.cpp`
- `tests/test_passenger.cpp`

## 修改

- `CMakeLists.txt`
- `README.md`
- `docs/ARCHITECTURE.md`
- `docs/FILES.md`
- `docs/PLAN.md`
- `docs/TEST_PLAN.md`
- `docs/WORKSPACE.md`
- `include/services/TrainSearchTypes.h`
- `include/services/TransferSearchTypes.h`
- `include/ui/MainWindow.h`
- `include/ui/dialogs/OrdersDialog.h`
- `include/ui/dialogs/RefundDialog.h`
- `include/ui/dialogs/TrainSearchDialog.h`
- `include/ui/dialogs/TransferSearchDialog.h`
- `include/ui/dialogs/WaitlistDialog.h`
- `include/ui/widgets/Banner.h`
- `main.cpp`
- `resources/styles/aurora.qss`
- `src/infrastructure/ApplicationController.cpp`
- `src/services/TransferSearchService.cpp`
- `src/ui/Workspace.cpp`
- `src/ui/dialogs/BookingDialog.cpp`
- `src/ui/dialogs/ChangeDialog.cpp`
- `src/ui/dialogs/JourneyTicket.cpp`
- `src/ui/dialogs/OrdersDialog.cpp`
- `src/ui/dialogs/RefundDialog.cpp`
- `src/ui/dialogs/TicketText.h`
- `src/ui/dialogs/TrainSearchDialog.cpp`
- `src/ui/dialogs/TransferActions.cpp`
- `src/ui/dialogs/TransferSearchDialog.cpp`
- `src/ui/dialogs/WaitRequestDialog.cpp`
- `src/ui/dialogs/WaitlistDialog.cpp`
- `src/ui/widgets/Banner.cpp`
- `tests/CMakeLists.txt`
- `tests/test_workspace.cpp`
- `../本地构建与测试.command`

---

# v1.1.0 工作区变更

## 新增

- `docs/WORKSPACE.md`
- `include/ui/pages/SeatBoard.h`
- `src/infrastructure/DirectOffer.cpp`
- `src/infrastructure/PracticeSchedule.cpp`
- `src/ui/Workspace.cpp`
- `src/ui/pages/SeatBoard.cpp`
- `tests/test_practice.cpp`
- `tests/test_workspace.cpp`

## 修改

- `CMakeLists.txt`
- `README.md`
- `docs/ARCHITECTURE.md`
- `docs/FILES.md`
- `docs/PLAN.md`
- `docs/TEST_PLAN.md`
- `include/infrastructure/ApplicationController.h`
- `include/ui/MainWindow.h`
- `include/ui/dialogs/SeatInventoryDialog.h`
- `include/ui/dialogs/TrainSearchDialog.h`
- `include/ui/widgets/Sidebar.h`
- `main.cpp`
- `resources/styles/aurora.qss`
- `src/infrastructure/ApplicationController.cpp`
- `src/infrastructure/DemoDataset.cpp`
- `src/infrastructure/DemoDataset.h`
- `src/ui/MainWindow.cpp`
- `src/ui/dialogs/BookingDialog.cpp`
- `src/ui/dialogs/ChangeDialog.cpp`
- `src/ui/dialogs/JourneyTicket.cpp`
- `src/ui/dialogs/OrdersDialog.cpp`
- `src/ui/dialogs/RefundDialog.cpp`
- `src/ui/dialogs/SeatInventoryDialog.cpp`
- `src/ui/dialogs/TicketText.h`
- `src/ui/dialogs/TrainSearchDialog.cpp`
- `src/ui/dialogs/TransferSearchDialog.cpp`
- `src/ui/dialogs/WaitRequestDialog.cpp`
- `src/ui/dialogs/WaitlistDialog.cpp`
- `src/ui/widgets/Sidebar.cpp`
- `tests/CMakeLists.txt`

工程外更新上级目录的本地构建与测试.command，使用独立构建目录。未删除原项目文件。

# v1.0.0 工程变动

- CMakeLists.txt 提升版本，Qt 运行时和应用包沿用编译版本值。
- tests/test_refundui.cpp 新增同座相邻单的真实退款回归，test_statisticsui.cpp 与 test_courseworkload.cpp 增强验收测量。
- README.md、PLAN、TEST_PLAN、REQUIREMENTS_MATRIX、FINAL_ACCEPTANCE_CHECKLIST 与本页同步交付记录。
- CORE_CODE_INDEX.md 新增 20 项真实源码位置。实验报告、答辩材料、测试记录及流图位于外层交付目录。

---

# 第八阶段 A 文件清单 · v0.9.1

按 v0.9.0 源项目副本逐文件比较 SHA-256，忽略 Finder 的 .DS_Store。原工程 365 个文件，新增 **50** 个，修改 **50** 个，删除 **0** 个。TASKBOOK.md 与用户原文件相同，AGENTS.md、全部 data 文件、自定义容器和 SeatAllocator 原有分配规则保持不变。

## 新增

```text
docs/AdminActivity.png
docs/AdminBackup.png
docs/AdminCenter.png
docs/AdminFleet.png
docs/AdminHome.png
docs/AdminLaunch.png
docs/AdminLinkedOrder.png
docs/AdminLogs.png
docs/AdminProtected.png
docs/AdminPublished.png
docs/AdminReview.png
docs/AdminRoute.png
docs/AdminSale.png
docs/AdminSeatMap.png
docs/AdminStatistics.png
docs/AdminTicket.png
docs/CODE_QUALITY.md
docs/CODE_READING_GUIDE.md
docs/DEMO_GUIDE.md
docs/FINAL_ACCEPTANCE_CHECKLIST.md
docs/REQUIREMENTS_MATRIX.md
docs/TRAIN_ADMIN_DESIGN.md
docs/UI_REVIEW.md
include/infrastructure/BackupService.h
include/services/TrainAdminService.h
include/services/TrainAdminTypes.h
include/ui/dialogs/BackupDialog.h
include/ui/dialogs/TrainEditorDialog.h
include/ui/pages/TrainManagementPage.h
include/ui/widgets/PlanStrip.h
src/infrastructure/BackupService.cpp
src/infrastructure/JournalMirror.cpp
src/infrastructure/JournalMirror.h
src/services/TrainAdminService.cpp
src/services/TrainAdminTransaction.cpp
src/services/TrainExchange.cpp
src/services/TrainReferences.cpp
src/ui/dialogs/BackupDialog.cpp
src/ui/dialogs/TrainEditorDialog.cpp
src/ui/pages/DashboardActivity.cpp
src/ui/pages/TrainManagementPage.cpp
src/ui/widgets/PlanStrip.cpp
tests/test_adminintegration.cpp
tests/test_admintransaction.cpp
tests/test_adminui.cpp
tests/test_backup.cpp
tests/test_courseworkload.cpp
tests/test_trainadmin.cpp
tests/test_trainimport.cpp
tests/test_trainreferences.cpp
```

## 修改

```text
CMakeLists.txt
README.md
docs/ALGORITHM.md
docs/ARCHITECTURE.md
docs/CHANGE_DESIGN.md
docs/DATA_FORMAT.md
docs/FILES.md
docs/PLAN.md
docs/TEST_PLAN.md
include/infrastructure/ApplicationController.h
include/infrastructure/JsonDataStore.h
include/infrastructure/StateDataStore.h
include/services/BookingTransactionService.h
include/services/ChangeTypes.h
include/ui/Theme.h
include/ui/dialogs/OperationLogsDialog.h
include/ui/dialogs/OrdersDialog.h
include/ui/dialogs/SeatInventoryDialog.h
include/ui/dialogs/SettingsDialog.h
include/ui/dialogs/TrainSearchDialog.h
include/ui/dialogs/TransferSearchDialog.h
include/ui/dialogs/WaitlistDialog.h
include/ui/pages/DashboardPage.h
include/ui/pages/StatisticsPage.h
resources/styles/aurora.qss
src/infrastructure/ApplicationController.cpp
src/infrastructure/StateDataStore.cpp
src/infrastructure/TrainJson.cpp
src/services/BookingTransactionService.cpp
src/services/ChangePreview.cpp
src/services/ChangeRules.cpp
src/ui/MainWindow.cpp
src/ui/Theme.cpp
src/ui/dialogs/BookingDialog.cpp
src/ui/dialogs/ChangeDialog.cpp
src/ui/dialogs/OperationLogsDialog.cpp
src/ui/dialogs/OrdersDialog.cpp
src/ui/dialogs/RefundDialog.cpp
src/ui/dialogs/SeatInventoryDialog.cpp
src/ui/dialogs/SettingsDialog.cpp
src/ui/dialogs/TrainSearchDialog.cpp
src/ui/dialogs/TransferSearchDialog.cpp
src/ui/dialogs/WaitlistDialog.cpp
src/ui/pages/DashboardPage.cpp
src/ui/pages/StatisticsPage.cpp
src/ui/widgets/JourneySeatPicker.cpp
tests/CMakeLists.txt
tests/test_bookingui.cpp
tests/test_change.cpp
tests/test_changeui.cpp
```

## 接口、测试与交付说明

- 状态 v4 与历史读写规则保持兼容。新增管理员维护、备份恢复、跨站改签、日志副本和 43 项测试，扩展原有界面。见 TEST_PLAN（本地 `TEST_PLAN.md`） 与 [TRAIN_ADMIN_DESIGN](TRAIN_ADMIN_DESIGN.md)。
- 项目外更新同级 AuroraRail.app、更新本地构建与测试.command。新增 AuroraRail-v0.9.1-开发报告.md、AuroraRail-v0.9.1-测试记录及压缩包。工作区 work/phase8a/original 保留原源码，旧应用位于 work/phase8a/previous.app。下文保留历史记录。

---

# 第七阶段 B 文件清单 · v0.9.0

按 v0.8.0 源项目副本逐文件比较 SHA-256，忽略 Finder 的 .DS_Store。原工程 318 个文件，新增 **47** 个，修改 **15** 个，删除 **0** 个。TASKBOOK.md 与用户原文件相同，AGENTS.md、全部 data 文件、自定义容器和 SeatAllocator 原有分配规则保持不变。

## 新增

```text
docs/STATISTICS_DESIGN.md
docs/STATISTICS_METRICS.md
docs/StatsFinance.png
docs/StatsHeat.png
docs/StatsHome.png
docs/StatsRanking.png
docs/StatsSmall.png
docs/StatsTrips.png
docs/StatsWait.png
docs/StatsWaterfall.png
include/infrastructure/StatisticsCsv.h
include/services/FinancialStatistics.h
include/services/InventoryStatistics.h
include/services/PassengerStatistics.h
include/services/StatisticsService.h
include/services/StatisticsTypes.h
include/services/TransferStatistics.h
include/services/WaitlistStatistics.h
include/ui/StatisticsText.h
include/ui/pages/StatisticsPage.h
include/ui/widgets/StatisticsChart.h
src/infrastructure/StatisticsCsv.cpp
src/infrastructure/StatisticsDemo.cpp
src/services/FinancialStatistics.cpp
src/services/InventoryStatistics.cpp
src/services/PassengerStatistics.cpp
src/services/StatisticsReport.cpp
src/services/StatisticsService.cpp
src/services/TransferStatistics.cpp
src/services/WaitlistStatistics.cpp
src/ui/pages/StatisticsPage.cpp
src/ui/pages/StatisticsPanels.cpp
src/ui/pages/StatisticsPanels.h
src/ui/widgets/StatisticsChart.cpp
src/ui/widgets/TrafficCharts.cpp
tests/StatisticsFixtures.h
tests/test_financialstatistics.cpp
tests/test_inventorystatistics.cpp
tests/test_passengerstatistics.cpp
tests/test_statistics.cpp
tests/test_statisticscharts.cpp
tests/test_statisticsexport.cpp
tests/test_statisticsfilters.cpp
tests/test_statisticsintegration.cpp
tests/test_statisticsui.cpp
tests/test_transferstatistics.cpp
tests/test_waitliststatistics.cpp
```

## 修改

```text
CMakeLists.txt
README.md
docs/ALGORITHM.md
docs/ARCHITECTURE.md
docs/DATA_FORMAT.md
docs/FILES.md
docs/PLAN.md
docs/TEST_PLAN.md
include/infrastructure/ApplicationController.h
include/ui/pages/DashboardPage.h
resources/styles/aurora.qss
src/infrastructure/ApplicationController.cpp
src/ui/MainWindow.cpp
src/ui/pages/DashboardPage.cpp
tests/CMakeLists.txt
```

## 接口、测试与交付说明

- 状态 v4 与历史读写规则保持兼容。新增统计快照、聚合、交互式图表、CSV、临时经营演示及 11 组共 61 项测试。见 TEST_PLAN（本地 `TEST_PLAN.md`） 与 [STATISTICS_DESIGN](STATISTICS_DESIGN.md)。
- 项目外更新同级 AuroraRail.app、更新本地构建与测试.command。新增 AuroraRail-v0.9.0-开发报告.md、AuroraRail-v0.9.0-测试记录及压缩包。工作区 work/phase7b/original 保留原源码，旧应用位于 work/phase7b/previous.app。下文保留历史记录。

---

# 第七阶段 A 文件清单 · v0.8.0

按 v0.7.1 源项目副本逐文件比较 SHA-256，忽略 Finder 的 .DS_Store。原工程 287 个文件，新增 **31** 个，修改 **44** 个，删除 **0** 个。TASKBOOK.md 与用户原文件相同，AGENTS.md、全部 data 文件、自定义容器和 SeatAllocator 原有分配规则保持不变。

## 新增

```text
docs/CHANGE_DESIGN.md
docs/ChangeCompare1200.png
docs/ChangeCompare960.png
docs/ChangeHistory.png
docs/ChangeReceipt1200.png
docs/ChangeRoutes.png
docs/ChangeSeats1200.png
include/services/ChangeRules.h
include/services/ChangeService.h
include/services/ChangeTypes.h
include/ui/dialogs/ChangeDialog.h
include/ui/dialogs/ChangeHistoryDialog.h
src/infrastructure/ChangeJson.cpp
src/infrastructure/ChangeJson.h
src/services/ChangeAllocation.cpp
src/services/ChangePreview.cpp
src/services/ChangeRules.cpp
src/services/ChangeService.cpp
src/services/ChangeSettlement.cpp
src/services/ChangeTransaction.cpp
src/ui/dialogs/ChangeDialog.cpp
src/ui/dialogs/ChangeHistoryDialog.cpp
tests/ChangeFixtures.h
tests/test_change.cpp
tests/test_changeallocation.cpp
tests/test_changeevents.cpp
tests/test_changerecovery.cpp
tests/test_changesettlement.cpp
tests/test_changestate.cpp
tests/test_changetransaction.cpp
tests/test_changeui.cpp
```

## 修改

```text
CMakeLists.txt
README.md
docs/ALGORITHM.md
docs/ARCHITECTURE.md
docs/DATA_FORMAT.md
docs/FILES.md
docs/PLAN.md
docs/TEST_PLAN.md
docs/TRANSACTIONAL_OUTBOX.md
include/infrastructure/ApplicationController.h
include/models/ChangeRecord.h
include/models/InventoryChangeEvent.h
include/models/OperationLogRecord.h
include/services/BookingService.h
include/services/BookingTransactionService.h
include/services/DeadlineService.h
include/ui/dialogs/OrdersDialog.h
include/ui/dialogs/TransferSearchDialog.h
include/ui/widgets/JourneySeatPicker.h
src/infrastructure/ActivityJson.cpp
src/infrastructure/ActivityRules.cpp
src/infrastructure/ApplicationController.cpp
src/infrastructure/StateDataStore.cpp
src/infrastructure/StateJson.cpp
src/infrastructure/StateJson.h
src/services/BookingService.cpp
src/services/BookingTransactionService.cpp
src/services/DeadlineService.cpp
src/services/InventoryRecoveryService.cpp
src/services/OperationLogService.cpp
src/services/OrderRules.cpp
src/ui/dialogs/OperationLogsDialog.cpp
src/ui/dialogs/OrdersDialog.cpp
src/ui/dialogs/RefundDialog.cpp
src/ui/dialogs/TransferSearchDialog.cpp
src/ui/widgets/JourneySeatPicker.cpp
tests/CMakeLists.txt
tests/RefundFixtures.h
tests/WaitFixtures.h
tests/test_controller.cpp
tests/test_refundstate.cpp
tests/test_state.cpp
tests/test_transferrecovery.cpp
tests/test_waitlist.cpp
```

## 接口、测试与交付说明

- 复用 Order.changeHistory，增加原单资格、候选库存、整单分配、差额、确认摘要和历史链校验。订单写入 v4。8 个新增组共 72 项。详见 TEST_PLAN（本地 `TEST_PLAN.md`） 和 [CHANGE_DESIGN](CHANGE_DESIGN.md)。
- 项目外更新同级 AuroraRail.app、更新本地构建与测试.command。新增 AuroraRail-v0.8.0-开发报告.md、AuroraRail-v0.8.0-测试记录及压缩包。工作区 work/phase7a/original 保留原源码，旧应用位于 work/phase7a/previous.app。下文保留历史记录。

---

# 第六阶段 B 文件清单 · v0.7.1

按 v0.7.0 源项目副本逐文件比较 SHA-256，忽略 Finder 的 .DS_Store。原工程 259 个文件，新增 **28** 个，修改 **61** 个，删除 **0** 个。TASKBOOK.md 与用户原文件相同，AGENTS.md、自定义容器、正式订单模型、管理器和 SeatAllocator 的分配规则均保留，仅扩展只读座位布局投影。

## 新增

```text
docs/JourneyCompact.png
docs/JourneyComparison.png
docs/JourneyConfirm.png
docs/JourneyFulfilled.png
docs/JourneyOrder.png
docs/JourneyPending.png
docs/JourneyRoutes1200.png
docs/JourneyRoutes1440.png
docs/JourneyRoutes960.png
docs/JourneySeats.png
docs/JourneyTicket.png
docs/JourneyWait.png
docs/TRANSFER_BOOKING.md
include/services/JourneyRequest.h
include/ui/widgets/JourneyScale.h
include/ui/widgets/JourneySeatPicker.h
src/services/JourneyRequest.cpp
src/ui/dialogs/JourneyTicket.cpp
src/ui/dialogs/TransferActions.cpp
src/ui/widgets/JourneyScale.cpp
src/ui/widgets/JourneySeatPicker.cpp
tests/JourneyFixtures.h
tests/test_transfer_topk.cpp
tests/test_transferbooking.cpp
tests/test_transferbookingui.cpp
tests/test_transferrecovery.cpp
tests/test_transfertransaction.cpp
tests/test_transferwaitlist.cpp
```

## 修改

```text
CMakeLists.txt
README.md
data/demo/README.md
data/demo/trains.json
data/demo/wait-passengers.json
docs/ALGORITHM.md
docs/ARCHITECTURE.md
docs/DATA_FORMAT.md
docs/FILES.md
docs/GRAPH_DESIGN.md
docs/PLAN.md
docs/TEST_PLAN.md
docs/TRANSACTIONAL_OUTBOX.md
docs/TRANSFER_SEARCH.md
docs/Transfer1440.png
docs/TransferEmpty.png
docs/TransferError.png
docs/TransferOvernight.png
docs/TransferRoutes.png
docs/WAITLIST_DESIGN.md
include/infrastructure/ApplicationController.h
include/models/SeatInventoryView.h
include/services/BookingService.h
include/services/BookingTransactionService.h
include/services/GraphBuilder.h
include/services/OperationLogService.h
include/services/TransferSearchService.h
include/services/TransferSearchTypes.h
include/services/WaitlistFulfillmentService.h
include/ui/dialogs/BookingDialog.h
include/ui/dialogs/TransferSearchDialog.h
include/ui/dialogs/WaitRequestDialog.h
include/ui/widgets/RouteTimeline.h
resources/styles/aurora.qss
src/infrastructure/ActivityRules.cpp
src/infrastructure/ApplicationController.cpp
src/managers/SeatAllocator.cpp
src/services/BookingService.cpp
src/services/BookingTransactionService.cpp
src/services/GraphBuilder.cpp
src/services/OperationLogService.cpp
src/services/TransferSearchService.cpp
src/services/WaitlistFulfillmentService.cpp
src/services/WaitlistService.cpp
src/ui/dialogs/BookingDialog.cpp
src/ui/dialogs/OrdersDialog.cpp
src/ui/dialogs/TrainSearchDialog.cpp
src/ui/dialogs/TransferSearchDialog.cpp
src/ui/dialogs/WaitRequestDialog.cpp
src/ui/dialogs/WaitlistDialog.cpp
src/ui/widgets/RouteTimeline.cpp
tests/BookingFixtures.h
tests/CMakeLists.txt
tests/TransferFixtures.h
tests/test_controller.cpp
tests/test_transaction.cpp
tests/test_transfer.cpp
tests/test_transferinventory.cpp
tests/test_transfersort.cpp
tests/test_transferui.cpp
tests/test_waitlistui.cpp
```

## 接口、测试与交付说明

- 站点邻接表使用既有 SinglyLinkedList，反向下界使用 LinkedQueue。TrainEdge、TransferRoute 组合原 GraphEdge、ItineraryResult，业务实体和存储格式不变。
- 正式和演示查询均经 ApplicationController 校验后进入只读服务。保留全部旧用例名，调整与新业务冲突的断言和夹具。6 个新组和原有界面组共增加 64 项，详见 TEST_PLAN（本地 `TEST_PLAN.md`）。
- 工程外另有同级应用 AuroraRail.app 和 AuroraRail-v0.7.1-开发报告.md。工作区 work/phase6b/original 保存开发前源码，构建产物和原包备份独立于工程。下文保留历史记录。

---

# 第六阶段 A 文件清单 · v0.7.0

按 v0.6.0 源项目副本逐文件比较 SHA-256，忽略 Finder 的 .DS_Store。原工程 231 个文件，新增 **28** 个，修改 **18** 个，删除 **0** 个。TASKBOOK.md 与用户原文件相同，AGENTS.md、自定义容器、正式订单模型、管理器与 SeatAllocator 的原实现均保留。

## 新增

```text
docs/GRAPH_DESIGN.md
docs/TRANSFER_SEARCH.md
docs/Transfer1440.png
docs/TransferEmpty.png
docs/TransferError.png
docs/TransferOvernight.png
docs/TransferRoutes.png
include/models/TrainEdge.h
include/services/GraphBuilder.h
include/services/TransferSearchService.h
include/services/TransferSearchTypes.h
include/structures/StationGraph.h
include/structures/StationNode.h
include/ui/dialogs/TransferSearchDialog.h
include/ui/widgets/RouteTimeline.h
src/services/GraphBuilder.cpp
src/services/TransferSearchService.cpp
src/structures/StationGraph.cpp
src/ui/dialogs/TransferSearchDialog.cpp
src/ui/widgets/RouteTimeline.cpp
tests/TransferFixtures.h
tests/test_graphbuilder.cpp
tests/test_stationgraph.cpp
tests/test_transfer.cpp
tests/test_transferinventory.cpp
tests/test_transfersort.cpp
tests/test_transfertime.cpp
tests/test_transferui.cpp
```

## 修改

```text
CMakeLists.txt
README.md
docs/ALGORITHM.md
docs/ARCHITECTURE.md
docs/FILES.md
docs/PLAN.md
docs/TEST_PLAN.md
include/infrastructure/ApplicationController.h
include/ui/dialogs/SettingsDialog.h
include/ui/widgets/Sidebar.h
resources/styles/aurora.qss
src/infrastructure/ApplicationController.cpp
src/ui/MainWindow.cpp
src/ui/dialogs/SettingsDialog.cpp
src/ui/dialogs/TicketText.h
src/ui/dialogs/TrainSearchDialog.cpp
src/ui/widgets/Sidebar.cpp
tests/CMakeLists.txt
```

## 接口、测试与交付说明

- 站点邻接表使用既有 SinglyLinkedList，反向下界使用 LinkedQueue。TrainEdge、TransferRoute 组合原 GraphEdge、ItineraryResult，业务实体和存储格式不变。
- 正式和演示查询均经 ApplicationController 校验后进入只读服务。所有旧测试源码不变。7 个新组共 75 项，详见 TEST_PLAN（本地 `TEST_PLAN.md`）。
- 工程外另有同级应用 AuroraRail.app 和 AuroraRail-v0.7.0-开发报告.md。工作区 work/phase6a/original 保存开发前源码，构建产物和原包备份独立于工程。下文保留历史记录。

---

# 第五阶段 B 文件清单 · v0.6.0

按 v0.5.0 源项目副本逐文件比较 SHA-256，忽略 Finder 的 .DS_Store。原工程 184 个文件，新增 **47** 个，修改 **38** 个，删除 **0** 个。TASKBOOK.md 与用户原文件相同，AGENTS.md、自定义容器、正式订单模型、管理器与 SeatAllocator 的原实现均保留。

## 新增

```text
data/demo/wait-passengers.json
docs/DEADLINE_DESIGN.md
docs/TRANSACTIONAL_OUTBOX.md
docs/WAITLIST_DESIGN.md
docs/WaitAfter.png
docs/WaitBefore.png
docs/WaitLogs.png
docs/WaitOrder.png
docs/WaitPending.png
docs/WaitQueue.png
docs/WaitQuote.png
docs/WaitReceipt.png
docs/WaitReleased.png
docs/WaitScan.png
docs/WaitSoldOut.png
docs/WaitTransfer.png
include/managers/WaitlistManager.h
include/models/OperationLogRecord.h
include/services/DeadlineService.h
include/services/OperationLogService.h
include/services/WaitlistFulfillmentService.h
include/services/WaitlistService.h
include/ui/dialogs/OperationLogsDialog.h
include/ui/dialogs/WaitRequestDialog.h
include/ui/dialogs/WaitlistDialog.h
include/ui/widgets/WaitQueueStrip.h
src/infrastructure/ActivityJson.cpp
src/infrastructure/ActivityJson.h
src/infrastructure/ActivityRules.cpp
src/managers/WaitlistManager.cpp
src/services/DeadlineService.cpp
src/services/OperationLogService.cpp
src/services/WaitlistFulfillmentService.cpp
src/services/WaitlistService.cpp
src/ui/dialogs/OperationLogsDialog.cpp
src/ui/dialogs/WaitRequestDialog.cpp
src/ui/dialogs/WaitlistDialog.cpp
src/ui/widgets/WaitQueueStrip.cpp
tests/WaitFixtures.h
tests/test_deadline.cpp
tests/test_fulfillment.cpp
tests/test_inventoryoutbox.cpp
tests/test_operationlog.cpp
tests/test_waitlist.cpp
tests/test_waitlistmanager.cpp
tests/test_waitlisttransaction.cpp
tests/test_waitlistui.cpp
```

## 修改

```text
CMakeLists.txt
README.md
data/demo/README.md
data/demo/course.qrc
docs/ALGORITHM.md
docs/ARCHITECTURE.md
docs/DATA_FORMAT.md
docs/FILES.md
docs/PLAN.md
docs/TEST_PLAN.md
include/infrastructure/ApplicationController.h
include/infrastructure/StateDataStore.h
include/models/InventoryChangeEvent.h
include/models/WaitOrder.h
include/services/BookingService.h
include/services/BookingTransactionService.h
include/ui/dialogs/OrdersDialog.h
include/ui/dialogs/TrainSearchDialog.h
include/ui/widgets/Sidebar.h
resources/styles/aurora.qss
src/infrastructure/ApplicationController.cpp
src/infrastructure/StateDataStore.cpp
src/infrastructure/StateJson.cpp
src/infrastructure/StateJson.h
src/services/BookingService.cpp
src/services/BookingTransactionService.cpp
src/services/RefundService.cpp
src/ui/MainWindow.cpp
src/ui/dialogs/OrdersDialog.cpp
src/ui/dialogs/SeatInventoryDialog.cpp
src/ui/dialogs/TrainSearchDialog.cpp
src/ui/widgets/Sidebar.cpp
tests/CMakeLists.txt
tests/RefundFixtures.h
tests/test_controller.cpp
tests/test_refundstate.cpp
tests/test_refundtransaction.cpp
tests/test_state.cpp
```

## 接口、测试与交付说明

- WaitOrder 继续使用 waitID、deadline、GraphEdge 和首段 seatPreference。补充逐段偏好与报价、快照时间、请求键和计数。原有队列与单链表实现没有改动。
- InventoryChangeEvent 新增事件 ID。StateData、BookingState 新增候补管理器和日志、事件集合。控制器持有 5 秒定时器，演示工厂保留原调用方式。购票和自动出票共用 BookingService 的行程校验和正式订单构造。退票事件同时入账。
- 原测试 358 项逐名保留，旧版格式构造、未来版本断言、重启确认事件后的修订号按 v3 调整。新增 8 组 90 项和 12 张 Release 界面截图。全部结果见 TEST_PLAN（本地 `TEST_PLAN.md`）。
- 新演示资源仅提供两组虚构联系人和乘客，用户须主动填入并确认。正式数据、原演示订单和车次 JSON 内容均未改写。
- 工程外已更新上级 AuroraRail.app 为 macOS arm64 0.6.0 Release，使用本地临时签名。原包备份为工作区 work/phase5b/previous.app，原工程副本在 work/phase5b/original。上级复编脚本未改，已执行通过。下文为各旧版清单。

---

# 第五阶段 A 文件清单 · 0.5.0

对比 v0.4.1 工程副本的 SHA-256 内容摘要。忽略 Finder 的 .DS_Store 文件。原工程 159 个文件，新增 **25** 个，修改 **34** 个，删除 **0** 个。TASKBOOK.md 与原需求文件逐字节一致。AGENTS.md、两套自写容器、OrderManager、SeatAllocator 及 data 目录均保持原样。

## 新增

```text
docs/RefundAdjacent.png
docs/RefundAfter.png
docs/RefundBefore.png
docs/RefundHistory.png
docs/RefundIdentity.png
docs/RefundInventory.png
docs/RefundPreview.png
docs/RefundProjected.png
docs/RefundReceipt.png
docs/RefundResale.png
docs/RefundTransfer.png
include/models/InventoryChangeEvent.h
include/models/RefundRecord.h
include/services/RefundService.h
include/ui/dialogs/RefundDialog.h
include/ui/widgets/InventoryMatrix.h
src/services/RefundService.cpp
src/ui/dialogs/RefundDialog.cpp
src/ui/widgets/InventoryMatrix.cpp
tests/RefundFixtures.h
tests/TransactionFiles.h
tests/test_refund.cpp
tests/test_refundstate.cpp
tests/test_refundtransaction.cpp
tests/test_refundui.cpp
```

## 修改

```text
CMakeLists.txt
README.md
docs/ALGORITHM.md
docs/ARCHITECTURE.md
docs/DATA_FORMAT.md
docs/FILES.md
docs/PLAN.md
docs/TEST_PLAN.md
include/infrastructure/ApplicationController.h
include/models/Order.h
include/services/BookingTransactionService.h
include/services/OrderRules.h
include/ui/dialogs/OrdersDialog.h
include/ui/dialogs/SeatInventoryDialog.h
resources/styles/aurora.qss
src/infrastructure/ApplicationController.cpp
src/infrastructure/JsonFile.cpp
src/infrastructure/JsonFile.h
src/infrastructure/StateDataStore.cpp
src/infrastructure/StateJson.cpp
src/infrastructure/StateJson.h
src/managers/TrainManager.cpp
src/services/BookingTransactionService.cpp
src/services/InventoryRecoveryService.cpp
src/services/OrderRules.cpp
src/ui/MainWindow.cpp
src/ui/Theme.cpp
src/ui/dialogs/OrdersDialog.cpp
src/ui/dialogs/SeatInventoryDialog.cpp
src/ui/dialogs/TrainSearchDialog.cpp
tests/CMakeLists.txt
tests/test_controller.cpp
tests/test_state.cpp
tests/test_transaction.cpp
```

## 兼容性和工程外交付

- Order 末尾新增可选 RefundRecord 和 v1 历史退票标记。OrderLeg、OrderStatus、occupiesInventory 和购票公开入口均保留。TrainManager 的普通编辑也执行已有的引用检查，避免历史车次被替换。
- 保留 BookingTransactionService 名称，内部共用 transact。应用控制器增加退票服务和库存变化监听入口，演示构造支持传入动画开关，原有无参调用仍可用。旧版无凭证退票测试按 v1 夹具运行，未来状态版本测试改用 3。
- 原库存窗口的表格渲染已提取为共享 InventoryMatrix。新增 11 张 Release 控件实测截图，含前后库存、历史、相邻区间与多段预览。原先各阶段的截图按历史保留。
- 上级 AuroraRail.app 已更新为 macOS arm64 0.5.0 Release 包。旧应用备份、原工程副本、构建目录和日志保存在工作区 work/phase5a。上级复编脚本未改，实跑通过 21 组。
- 验收记录（本地 `TEST_PLAN.md`） 列出 72 项新增测试与复现命令。下文保留早期版本的历史清单。

---

# 第四阶段 B 文件清单 · 0.4.1

对比 v0.4.0 工程副本的 SHA-256 内容摘要。忽略 Finder 的 .DS_Store 文件。原工程 131 个文件，新增 **28** 个，修改 **39** 个，删除 **0** 个。TASKBOOK.md 与原需求文件逐字节一致。AGENTS.md、两套自写容器、TrainManager 和 OrderManager 的公开签名及实现保持原样。

## 新增

```text
docs/AfterBooking.png
docs/Allocation.png
docs/Confirm.png
docs/Itinerary.png
docs/Orders.png
docs/Passengers.png
docs/Ticket.png
docs/Timeline.png
include/infrastructure/StateDataStore.h
include/services/BookingService.h
include/services/BookingTransactionService.h
include/services/OrderRules.h
include/ui/dialogs/BookingDialog.h
include/ui/dialogs/OrdersDialog.h
src/infrastructure/StateDataStore.cpp
src/infrastructure/StateJson.cpp
src/infrastructure/StateJson.h
src/services/BookingService.cpp
src/services/BookingTransactionService.cpp
src/services/OrderRules.cpp
src/ui/dialogs/BookingDialog.cpp
src/ui/dialogs/OrdersDialog.cpp
src/ui/dialogs/TicketText.h
tests/BookingFixtures.h
tests/test_booking.cpp
tests/test_bookingui.cpp
tests/test_state.cpp
tests/test_transaction.cpp
```

## 修改

```text
CMakeLists.txt
README.md
data/demo/README.md
data/demo/demo-orders.json
docs/ALGORITHM.md
docs/ARCHITECTURE.md
docs/DATA_FORMAT.md
docs/DirectSearch.png
docs/FILES.md
docs/Home.png
docs/PLAN.md
docs/TEST_PLAN.md
include/common/ServiceResult.h
include/infrastructure/ApplicationController.h
include/infrastructure/JsonDataStore.h
include/managers/SeatAllocator.h
include/models/Order.h
include/models/OrderLeg.h
include/ui/dialogs/TrainSearchDialog.h
include/ui/widgets/Sidebar.h
resources/styles/aurora.qss
src/infrastructure/ApplicationController.cpp
src/infrastructure/DemoDataset.cpp
src/infrastructure/DemoDataset.h
src/infrastructure/JsonDataStore.cpp
src/infrastructure/JsonFile.cpp
src/infrastructure/JsonFile.h
src/infrastructure/TrainJson.cpp
src/managers/SeatAllocator.cpp
src/managers/SeatSelection.cpp
src/services/InventoryRecoveryService.cpp
src/services/TrainSearchService.cpp
src/ui/MainWindow.cpp
src/ui/Theme.cpp
src/ui/dialogs/TrainSearchDialog.cpp
src/ui/widgets/Sidebar.cpp
tests/CMakeLists.txt
tests/InventoryFixtures.h
tests/test_inventoryrecovery.cpp
```

## 兼容性和工程外交付

- Order 沿用 createTime、ticketCount 和多段 legs，末尾追加预期段数、逐人姓名、更新时间、幂等键。OrderLeg 末尾追加席别，旧聚合初始化仍可编译。恢复夹具补齐新字段。OrderStatus 枚举顺序不变，ServiceResult 在末尾追加交易错误。
- BookingState 复用原链表的 noexcept 移动语义。TrainSearchDialog 保留只读构造并增加可写控制器路径。CMake 增加 rail_inventory，使存储层与交易层能共用恢复与金额规则且没有循环依赖。
- 仅更新 data/demo 的说明和模拟订单。正式目录根未创建业务数据，data/backup 原内容未改。Inventory.png 与 LastInterval.png 重新渲染后若摘要相同则不列作修改。
- 上级 AuroraRail.app 已更新为 macOS arm64 0.4.1 Release 包。原应用备份、原工程副本、构建目录及日志在工作区 work/phase4b。上级复编脚本未改，实跑通过 17 组。
- 验收记录（本地 `TEST_PLAN.md`）列出全部 93 个新增测试与复现命令。下文保留早期版本的历史清单。

---

# 第四阶段 A 文件清单 · 0.4.0

根据开发前 109 个工程文件的 SHA-256 摘要逐一比对，忽略 Finder 的 .DS_Store 文件。新增 **22** 个，修改 **30** 个，删除 **0** 个。TASKBOOK.md 与外部需求原件逐字节相同。AGENTS.md、自写链表和队列、原有 Train、Seat、SeatPreference、OrderLeg、OrderManager 以及 data/backup 内容未变。

## 新增

```text
data/demo/README.md
data/demo/course.qrc
data/demo/demo-orders.json
data/demo/trains.json
docs/Inventory.png
docs/LastInterval.png
include/managers/SeatAllocator.h
include/models/SeatAllocationPlan.h
include/models/SeatInventoryView.h
include/services/InventoryRecoveryService.h
include/ui/dialogs/SeatInventoryDialog.h
include/ui/widgets/IntervalStrip.h
src/infrastructure/DemoDataset.cpp
src/infrastructure/DemoDataset.h
src/managers/SeatAllocator.cpp
src/managers/SeatSelection.cpp
src/services/InventoryRecoveryService.cpp
src/ui/dialogs/SeatInventoryDialog.cpp
src/ui/widgets/IntervalStrip.cpp
tests/InventoryFixtures.h
tests/test_inventoryrecovery.cpp
tests/test_seatallocator.cpp
```

## 修改

```text
CMakeLists.txt
README.md
docs/ALGORITHM.md
docs/ARCHITECTURE.md
docs/DATA_FORMAT.md
docs/DirectSearch.png
docs/FILES.md
docs/Home.png
docs/PLAN.md
docs/TEST_PLAN.md
include/common/ServiceResult.h
include/infrastructure/ApplicationController.h
include/infrastructure/JsonDataStore.h
include/managers/TrainManager.h
include/models/Order.h
include/services/TrainSearchService.h
include/services/TrainSearchTypes.h
include/ui/MainWindow.h
include/ui/dialogs/TrainSearchDialog.h
resources/styles/aurora.qss
src/infrastructure/ApplicationController.cpp
src/infrastructure/JsonDataStore.cpp
src/managers/TrainManager.cpp
src/services/TrainSearchService.cpp
src/ui/MainWindow.cpp
src/ui/dialogs/TrainSearchDialog.cpp
tests/CMakeLists.txt
tests/test_controller.cpp
tests/test_desktop.cpp
tests/test_search.cpp
```

## 兼容性与交付

1. Order.h 在状态枚举末尾增加 CANCELLED，保留原 ACTIVE 和 REFUNDED 的值。TrainManager 公开方法签名不变，增加内部批量库存发布方法，并保护有订单占用的运行实例。查询条件、结果和排序枚举在原有字段后扩展。
2. 第三阶段的 test_search.cpp 仅补充有效座位夹具和新测试，原断言仍然生效。测试覆盖和复现命令见 TEST_PLAN.md（本地 `TEST_PLAN.md`）。
3. 所有演示源文件位于 data/demo，正式目录根未创建运行数据。Home.png、DirectSearch.png 更新为当前界面。两张新增的矩阵图用于说明相邻复用和部分区间可用性。
4. 工程上一级 AuroraRail.app 更新为内含 Qt 和课程演示资源的 0.4.0 arm64 Release 包。原复编脚本已实测，保持原样。基线快照、构建、测试日志和旧应用备份保存在工作区 work/phase4a。以下清单保留各阶段当时的历史记录。

---

# 第三阶段文件清单 · 0.3.0

以本阶段开始前的 88 个文件的 SHA-256 摘要为基线。工程内新增 21 个、修改 20 个、删除 0 个。第一、二阶段实体、管理器、结构模板、原有 6 组测试源码、TASKBOOK.md、AGENTS.md 与 data 均保持原样。

## 新增

```text
docs/DirectSearch.png
include/infrastructure/ApplicationController.h
include/infrastructure/JsonDataStore.h
include/models/SystemSettings.h
include/services/TrainSearchService.h
include/services/TrainSearchTypes.h
include/ui/dialogs/TrainSearchDialog.h
src/infrastructure/ApplicationController.cpp
src/infrastructure/JsonDataStore.cpp
src/infrastructure/JsonFile.cpp
src/infrastructure/JsonFile.h
src/infrastructure/TrainJson.cpp
src/infrastructure/TrainValidation.cpp
src/services/TrainSearchService.cpp
src/ui/dialogs/TrainSearchDialog.cpp
tests/JsonFixtures.h
tests/test_controller.cpp
tests/test_desktop.cpp
tests/test_persistence.cpp
tests/test_search.cpp
tests/test_settings.cpp
```

## 修改

```text
CMakeLists.txt
README.md
docs/ALGORITHM.md
docs/ARCHITECTURE.md
docs/DATA_FORMAT.md
docs/FILES.md
docs/Home.png
docs/PLAN.md
docs/TEST_PLAN.md
include/common/ServiceResult.h
include/ui/MainWindow.h
include/ui/dialogs/SettingsDialog.h
include/ui/widgets/Sidebar.h
main.cpp
resources/styles/aurora.qss
src/ui/MainWindow.cpp
src/ui/dialogs/SettingsDialog.cpp
src/ui/pages/DashboardPage.cpp
src/ui/widgets/Sidebar.cpp
tests/CMakeLists.txt
```

## 工程目录以外

- 上一级的 `AuroraRail.app` 已更新为 0.3.0 的 macOS arm64 Release 包，包含 Qt 运行库。`本地构建与测试.command` 原样保留并实际运行。
- 中间构建、基线摘要、测试日志和旧应用备份位于工作区的 `work/phase3`，不属于工程源码。未向正式数据目录添加 JSON 样例。
- `docs/Home.png` 是当前版本首页，`docs/DirectSearch.png` 是隔离测试中渲染的直达查询窗口。下方保留前两阶段历史清单。

---

# 第二阶段文件清单

与开发前保存的逐文件 SHA-256 摘要对比，新增 12 个文件，修改 8 个文件，没有删除。第一阶段的实体、UI、资源、入口、原测试、任务书、开发约定及 data 目录均未改动。工程外原有的应用包和复编脚本保留。

## 新增

```text
include/common/ServiceResult.h
include/managers/OrderManager.h
include/managers/TrainManager.h
include/structures/LinkedQueue.h
include/structures/SinglyLinkedList.h
src/managers/OrderManager.cpp
src/managers/TrainManager.cpp
tests/test_linkedlist.cpp
tests/test_ordermanager.cpp
tests/test_queue.cpp
tests/test_trainmanager.cpp
tools/node_allocation_audit.cpp
```

## 修改

```text
CMakeLists.txt
README.md
docs/ALGORITHM.md
docs/ARCHITECTURE.md
docs/FILES.md
docs/PLAN.md
docs/TEST_PLAN.md
tests/CMakeLists.txt
```

根 CMake 注册两个结构模板与管理库。测试 CMake 增加四个独立目标。README 和 docs 更新第二阶段模块边界、算法、计划、验收与变更记录。

---

# 第一阶段文件清单

初始工作区没有项目代码。下列文件均为新增。TASKBOOK.md 是原件的逐字节副本。未修改或删除用户已有文件。空目录用 .gitkeep 保留。

工程外同级交付物为 AuroraRail.app（本机 Release 应用）和 本地构建与测试.command（Debug 复编入口）。

## 工程内文件

```text
.gitignore
AGENTS.md
CMakeLists.txt
README.md
TASKBOOK.md
data/backup/.gitkeep
docs/ALGORITHM.md
docs/ARCHITECTURE.md
docs/DATA_FORMAT.md
docs/DEFENSE_GUIDE.md
docs/FILES.md
docs/Home.png
docs/PLAN.md
docs/TEST_PLAN.md
include/infrastructure/.gitkeep
include/managers/.gitkeep
include/models/ChangeRecord.h
include/models/GraphEdge.h
include/models/ItineraryResult.h
include/models/Order.h
include/models/OrderLeg.h
include/models/Seat.h
include/models/SeatPreference.h
include/models/SeatTypes.h
include/models/StationStop.h
include/models/Train.h
include/models/WaitOrder.h
include/services/.gitkeep
include/structures/.gitkeep
include/ui/DesignTokens.h
include/ui/MainWindow.h
include/ui/Theme.h
include/ui/dialogs/SettingsDialog.h
include/ui/models/.gitkeep
include/ui/pages/DashboardPage.h
include/ui/widgets/Banner.h
include/ui/widgets/Sidebar.h
main.cpp
resources/icons/AuroraRail.icns
resources/icons/brand.svg
resources/icons/calendar.svg
resources/icons/chart.svg
resources/icons/check.svg
resources/icons/home.svg
resources/icons/info.svg
resources/icons/lock.svg
resources/icons/log.svg
resources/icons/menu.svg
resources/icons/orders.svg
resources/icons/refund.svg
resources/icons/search.svg
resources/icons/seat.svg
resources/icons/settings.svg
resources/icons/ticket.svg
resources/icons/train.svg
resources/icons/transfer.svg
resources/icons/user.svg
resources/icons/wait.svg
resources/icons/wallet.svg
resources/images/express.svg
resources/resources.qrc
resources/styles/aurora.qss
src/infrastructure/.gitkeep
src/managers/.gitkeep
src/models/GraphEdge.cpp
src/services/.gitkeep
src/ui/MainWindow.cpp
src/ui/Theme.cpp
src/ui/dialogs/SettingsDialog.cpp
src/ui/models/.gitkeep
src/ui/pages/DashboardPage.cpp
src/ui/widgets/Banner.cpp
src/ui/widgets/Sidebar.cpp
tests/CMakeLists.txt
tests/test_models.cpp
tests/test_window.cpp
```
