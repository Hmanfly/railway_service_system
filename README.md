# Aurora Rail · 高铁票务系统

**v1.2.2** · C++17 · Qt 6 Widgets · CMake · 本地 JSON 存储

Aurora Rail 是一套可以离线运行的高铁票务桌面应用。旅客可以查直达和中转车票、逐段选座、购票、候补、退票和改签。管理员通过「经营动态」维护车次、查看区间库存、分析客流和管理备份。

[快速开始](#快速开始) · [使用模拟数据](#使用模拟数据) · [项目结构](项目结构说明.md) · [代码说明](代码说明.md) · [任务书](TASKBOOK.md)

## 快速开始

已有本地交付包的 Apple Silicon Mac 用户可直接双击包中的 `AuroraRail.app`。从 GitHub 克隆后，请在**仓库根目录**构建。也可以用 Qt Creator 打开 [CMakeLists.txt](CMakeLists.txt)，选择 Qt 6 桌面套件，运行 `AuroraRail` 目标。

### 1. 准备环境

| 依赖 | 要求 |
|---|---|
| C++ 编译器 | 支持 C++17，例如 Apple Clang、GCC 或 MSVC |
| CMake | 3.21 或更高版本 |
| Qt | 6.5 或更高的 Qt 6，包含 Core、Widgets、Svg、Concurrent、Network，运行测试还需 Test |

### 2. 构建与测试

```sh
git clone https://github.com/Hmanfly/railway_service_system.git
cd railway_service_system
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --config Release --parallel 4
ctest --test-dir build -C Release --output-on-failure
```

- 若提示找不到 `Qt6Config.cmake`，请在第一条 `cmake` 命令后加上 `-DCMAKE_PREFIX_PATH="<Qt 套件目录>"`。该目录下应有 `lib/cmake/Qt6/Qt6Config.cmake`。
- macOS 也可直接运行 [本地构建与测试.command](本地构建与测试.command)。脚本会在 `build-debug/` 编译 Debug 版本并运行测试。
- 从旧版目录结构升级时请选用空的构建目录，避免 CMake 缓存继续引用原源码路径。

### 3. 启动应用

| 环境 | Release 启动命令 |
|---|---|
| macOS · Ninja 或 Makefiles | `open build/AuroraRail.app` |
| Linux · Ninja 或 Makefiles | `./build/AuroraRail` |
| Windows · Visual Studio 生成器，PowerShell | `.\build\Release\AuroraRail.exe` |

首次在内置线路中查票，可以先查 **云港东 → 岚城南**，选择仍在售的日期。默认只显示余票充足的方案，勾选「含候补车次」或「含候补路线」可查看缺票方案。

在「我的订单」输入下单手机号和乘客姓名，也可以用对应单号代替姓名。首次进入「经营动态」时由管理员创建本机账号和密码。应用只做本地信息核对和模拟结算，请使用虚构信息。详见 [旅客与管理员使用指南](docs/WORKSPACE.md)。

## 使用模拟数据

仓库提供两种用途不同的数据。日常运行可直接使用内置线路。

| 位置 | 用途 |
|---|---|
| [模拟数据/](模拟数据/) | 独立的 2026 年 12 月 15 日至 31 日初始快照。含 272 趟车、85 笔订单、405 个乘车人次和 34 笔候补。 |
| [data/demo/](data/demo/) | 由 Qt 资源系统编入应用的线路模板和测试夹具。修改后需重新构建。 |

**请使用副本练习。** 程序启动时会处理已到期的候补，退票、改签也会写回当前目录。下面的命令会在 macOS 上复制一份初始快照，并用 Release 构建启动。

```sh
practice="$(mktemp -d)" &&
  cp -R "模拟数据/." "$practice/" &&
  echo "$practice" &&
  ./build/AuroraRail.app/Contents/MacOS/AuroraRail --practice-dir "$practice"
```

程序使用实际时钟。超过售票截止时间的班次可用于查看历史记录。想练习新交易，可在经营端补充未来班次。自有数据可用 `--data-dir <目录>` 打开，程序不会向该目录自动添加模拟订单。

### 日期过了，如何验证候补兑现？

[模拟旅客查询表](模拟数据/模拟旅客查询表.md) 给出了操作步骤和虚构乘客信息。要随时重现完整过程，可以运行使用固定时钟和临时目录的 [十二月集成测试](tests/test_december.cpp)。

```sh
ctest --test-dir build -C Release -R '^december$' -V
```

其中一项测试让 G815 退票释放 4 个一等座。队首 3 人先获得座位，余下 1 席不足以满足下一组 2 人，第二组继续等待。这一过程同时检验了队列顺序和整单分配。

## 源码导航

| 想了解的问题 | 建议从这里开始 |
|---|---|
| 程序如何启动、选择数据目录？ | [main.cpp](main.cpp) → [ApplicationController](src/infrastructure/ApplicationController.cpp) → [旅客主窗口](src/ui/PassengerWindow.cpp) |
| 单链表和链式队列用在哪里？ | [单链表与稳定归并排序](include/structures/SinglyLinkedList.h) · [链式队列](include/structures/LinkedQueue.h) · [管理器](src/managers/) |
| 同一座位如何分段复用？ | [区间库存](src/managers/SeatAllocator.cpp) · [选座规则](src/managers/SeatSelection.cpp) · [库存恢复](src/services/InventoryRecoveryService.cpp) |
| 如何搜索跨日换乘？ | [建图](src/services/GraphBuilder.cpp) → [反向 BFS](src/structures/StationGraph.cpp) → [有界 DFS 与排序](src/services/TransferSearchService.cpp) |
| 如何保证多段购票、退改签和候补的一致性？ | [票务事务](src/services/BookingTransactionService.cpp) · [动态状态存储](src/infrastructure/StateDataStore.cpp) · [候补自动兑现](src/services/WaitlistFulfillmentService.cpp) |
| 如何调整界面和验证行为？ | [Qt 界面](src/ui/) · [图标与样式](resources/) · [Qt Test 用例](tests/) |

进一步阅读 [系统架构](docs/ARCHITECTURE.md)、[算法与复杂度](docs/ALGORITHM.md)、[数据格式](docs/DATA_FORMAT.md) 和 [统计口径](docs/STATISTICS_METRICS.md)。
