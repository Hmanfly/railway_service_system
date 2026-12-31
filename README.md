# Aurora Rail · 高铁票务管理系统

C++17 和 Qt 6 Widgets 编写的本地桌面应用，当前版本 **v1.2.2**。旅客可查直达与中转车票、选座、购票、候补、整单退票和改签。管理员可维护车次、查看库存和统计、备份与恢复数据。所有车次、乘客和结算均为课程模拟。

## 从源码运行

在仓库根目录执行以下命令。需要 CMake 3.21 以上、支持 C++17 的编译器及 Qt 6.5 以上的 Core、Widgets、Svg、Concurrent、Network、Test 模块。如未自动找到 Qt，请将 `CMAKE_PREFIX_PATH` 指向已安装的 Qt 套件目录。

```sh
cmake -S outputs/HighSpeedRailwaySystem -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --config Release --parallel 4
ctest --test-dir build -C Release --output-on-failure
```

在 macOS 上使用单配置生成器时，执行 `open build/AuroraRail.app`。也可以用 Qt Creator 直接打开 [CMakeLists.txt](outputs/HighSpeedRailwaySystem/CMakeLists.txt)。macOS 用户还可运行 [本地构建与测试.command](outputs/本地构建与测试.command) 完成 Debug 构建及测试。仓库不含预编译应用或 Qt SDK。

## 使用模拟数据

启动后可使用内置线路。若要独立复现随附的 2026 年 12 月数据，先复制到临时目录。以下命令适用于上面的 macOS Release 构建。

```sh
practice="$(mktemp -d)" &&
  cp -R outputs/模拟数据/. "$practice/" &&
  ./build/AuroraRail.app/Contents/MacOS/AuroraRail --practice-dir "$practice"
```

初始数据包含 272 个运行实例、85 笔模拟订单和 34 笔候补。应用按实际时间处理截止和过期，历史班次可用于查阅。需要练习新交易时，可通过管理员入口补充未来班次。请勿将运行后的业务目录或个人信息提交到仓库。

## 源码导航

| 内容 | 入口 |
|---|---|
| 需求与模块分工 | [原始任务书](outputs/HighSpeedRailwaySystem/TASKBOOK.md) · [项目结构](outputs/项目结构说明.md) · [代码说明](outputs/代码说明.md) |
| 单链表、链式队列和站点图 | [数据结构](outputs/HighSpeedRailwaySystem/include/structures/) · [核心算法](outputs/HighSpeedRailwaySystem/docs/ALGORITHM.md) |
| 座位区间、交易和候补 | [管理器](outputs/HighSpeedRailwaySystem/src/managers/) · [业务服务](outputs/HighSpeedRailwaySystem/src/services/) |
| 车次文件与订单恢复 | [持久化实现](outputs/HighSpeedRailwaySystem/src/infrastructure/) · [数据格式](outputs/HighSpeedRailwaySystem/docs/DATA_FORMAT.md) |
| Qt 界面与运行资源 | [窗口和控件](outputs/HighSpeedRailwaySystem/src/ui/) · [图标与样式](outputs/HighSpeedRailwaySystem/resources/) |
| 测试和操作示例 | [Qt Test](outputs/HighSpeedRailwaySystem/tests/) · [模拟旅客查询表](outputs/模拟数据/模拟旅客查询表.md) · [使用指南](outputs/HighSpeedRailwaySystem/docs/WORKSPACE.md) |
