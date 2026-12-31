# Aurora Rail 桌面工程。实体、界面和测试分别构建。
cmake_minimum_required(VERSION 3.21)
project(HighSpeedRailwaySystem VERSION 1.2.2 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(MSVC)
    add_compile_options(/utf-8 /W4)
else()
    add_compile_options(-Wall -Wextra)
endif()

include(CTest)
find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets Svg Concurrent Network)

add_library(rail_models STATIC
    include/models/SystemSettings.h
    include/models/SeatTypes.h
    include/models/Seat.h
    include/models/SeatPreference.h
    include/models/SeatAllocationPlan.h
    include/models/SeatInventoryView.h
    include/models/StationStop.h
    include/models/Train.h
    include/models/OrderLeg.h
    include/models/ChangeRecord.h
    include/models/OperationLogRecord.h
    include/models/InventoryChangeEvent.h
    include/models/RefundRecord.h
    include/models/Order.h
    include/models/TrainEdge.h
    include/models/GraphEdge.h
    src/models/GraphEdge.cpp
    include/models/WaitOrder.h
    include/models/ItineraryResult.h
)
target_include_directories(rail_models PUBLIC include)
target_link_libraries(rail_models PUBLIC Qt6::Core)

# 两个通用模板仅依赖 C++17，使用时按元素类型实例化。
add_library(rail_structures INTERFACE)
target_include_directories(rail_structures INTERFACE include)
target_sources(rail_structures INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/include/structures/SinglyLinkedList.h
    ${CMAKE_CURRENT_SOURCE_DIR}/include/structures/LinkedQueue.h
)

add_library(rail_graph STATIC
    include/structures/StationNode.h
    include/structures/StationGraph.h
    src/structures/StationGraph.cpp
)
target_link_libraries(rail_graph PUBLIC rail_models rail_structures)

add_library(rail_managers STATIC
    include/common/ServiceResult.h
    include/managers/SeatAllocator.h
    src/managers/SeatAllocator.cpp
    src/managers/SeatSelection.cpp
    include/managers/TrainManager.h
    src/managers/TrainManager.cpp
    include/managers/WaitlistManager.h
    src/managers/WaitlistManager.cpp
    include/managers/OrderManager.h
    src/managers/OrderManager.cpp
)
target_link_libraries(rail_managers PUBLIC rail_models rail_structures)

add_library(rail_inventory STATIC
    include/services/OperationLogService.h
    src/services/OperationLogService.cpp
    include/services/DeadlineService.h
    src/services/DeadlineService.cpp
    include/services/OrderRules.h
    src/services/OrderRules.cpp
    src/services/ChangeRules.cpp
    include/services/ChangeRules.h
    include/services/InventoryRecoveryService.h
    src/services/InventoryRecoveryService.cpp
)
target_link_libraries(rail_inventory PUBLIC rail_managers)

add_library(rail_storage STATIC
    src/infrastructure/JournalMirror.cpp
    include/infrastructure/StateDataStore.h
    src/infrastructure/StateDataStore.cpp
    src/infrastructure/StateJson.h
    src/infrastructure/StateJson.cpp
    src/infrastructure/ChangeJson.cpp
    src/infrastructure/ChangeJson.h
    src/infrastructure/ActivityJson.h
    src/infrastructure/ActivityJson.cpp
    src/infrastructure/ActivityRules.cpp
    include/infrastructure/JsonDataStore.h
    src/infrastructure/JsonFile.h
    src/infrastructure/JsonFile.cpp
    src/infrastructure/JsonDataStore.cpp
    src/infrastructure/TrainValidation.cpp
    src/infrastructure/TrainJson.cpp
)
target_link_libraries(rail_storage PUBLIC rail_inventory)

add_library(rail_services STATIC
    include/services/PassengerLookup.h
    src/services/TrainExchange.cpp
    src/services/TrainAdminTransaction.cpp
    include/services/TrainAdminService.h src/services/TrainAdminService.cpp
    include/services/TrainAdminTypes.h src/services/TrainReferences.cpp
    src/services/TransferStatistics.cpp
    include/services/TransferStatistics.h
    src/services/WaitlistStatistics.cpp
    include/services/WaitlistStatistics.h
    src/services/InventoryStatistics.cpp
    include/services/InventoryStatistics.h
    src/services/PassengerStatistics.cpp
    include/services/PassengerStatistics.h
    src/services/FinancialStatistics.cpp
    include/services/FinancialStatistics.h
    src/services/StatisticsService.cpp
    src/services/StatisticsReport.cpp
    include/services/StatisticsService.h
    include/services/StatisticsTypes.h
    include/services/JourneyRequest.h
    src/services/JourneyRequest.cpp
    include/services/TransferSearchTypes.h
    include/services/TransferSearchService.h
    src/services/TransferSearchService.cpp
    include/services/GraphBuilder.h
    src/services/GraphBuilder.cpp
    include/services/TrainSearchTypes.h
    include/services/TrainSearchService.h
    src/services/TrainSearchService.cpp
    include/services/RefundService.h
    src/services/RefundService.cpp
    include/services/WaitlistFulfillmentService.h
    src/services/WaitlistFulfillmentService.cpp
    include/services/WaitlistService.h
    src/services/WaitlistService.cpp
    include/services/BookingService.h
    src/services/BookingService.cpp
    include/services/ChangeTypes.h
    include/services/ChangeService.h
    src/services/ChangeSettlement.cpp
    src/services/ChangeService.cpp
    src/services/ChangeAllocation.cpp
    src/services/ChangePreview.cpp
    src/services/ChangeTransaction.cpp
    include/services/BookingTransactionService.h
    src/services/BookingTransactionService.cpp
)
target_link_libraries(rail_services PUBLIC rail_storage rail_graph)

add_library(rail_controller STATIC
    include/infrastructure/AdminAccount.h
    src/infrastructure/AdminAccount.cpp
    src/infrastructure/PracticeSchedule.cpp
    src/infrastructure/PracticePassengers.cpp
    src/infrastructure/DirectOffer.cpp
    src/infrastructure/BackupService.cpp
    src/infrastructure/StatisticsDemo.cpp
    src/infrastructure/StatisticsCsv.cpp
    include/infrastructure/StatisticsCsv.h
    data/demo/course.qrc
    src/infrastructure/DemoDataset.h
    src/infrastructure/DemoDataset.cpp
    include/infrastructure/ApplicationController.h
    src/infrastructure/ApplicationController.cpp
)
target_link_libraries(rail_controller PUBLIC rail_storage rail_services PRIVATE Qt6::Network)

add_library(rail_ui STATIC
    include/ui/PassengerWindow.h
    include/ui/pages/TicketPage.h
    src/ui/PassengerWindow.cpp
    src/ui/OperationsAccess.cpp
    src/ui/pages/TicketPage.cpp
    include/ui/pages/SeatBoard.h src/ui/pages/SeatBoard.cpp
    src/ui/pages/DashboardActivity.cpp
    include/ui/dialogs/BackupDialog.h src/ui/dialogs/BackupDialog.cpp
    include/ui/pages/TrainManagementPage.h src/ui/pages/TrainManagementPage.cpp
    include/ui/widgets/PlanStrip.h src/ui/widgets/PlanStrip.cpp
    include/ui/dialogs/TrainEditorDialog.h src/ui/dialogs/TrainEditorDialog.cpp
    include/ui/pages/StatisticsPage.h src/ui/pages/StatisticsPage.cpp
    src/ui/pages/StatisticsPanels.h src/ui/pages/StatisticsPanels.cpp
    include/ui/widgets/StatisticsChart.h include/ui/StatisticsText.h
    src/ui/widgets/StatisticsChart.cpp src/ui/widgets/TrafficCharts.cpp
    include/ui/widgets/WaitQueueStrip.h
    src/ui/widgets/WaitQueueStrip.cpp
    include/ui/dialogs/WaitlistDialog.h
    src/ui/dialogs/WaitlistDialog.cpp
    include/ui/dialogs/WaitRequestDialog.h
    src/ui/dialogs/WaitRequestDialog.cpp
    include/ui/dialogs/OperationLogsDialog.h
    src/ui/dialogs/OperationLogsDialog.cpp

    include/ui/dialogs/RefundDialog.h
    src/ui/dialogs/RefundDialog.cpp
    include/ui/dialogs/OrdersDialog.h
    src/ui/dialogs/OrdersDialog.cpp
    include/ui/dialogs/ChangeDialog.h
    src/ui/dialogs/ChangeDialog.cpp
    include/ui/dialogs/ChangeHistoryDialog.h
    src/ui/dialogs/ChangeHistoryDialog.cpp
    include/ui/dialogs/BookingDialog.h
    src/ui/dialogs/BookingDialog.cpp
    src/ui/dialogs/JourneyTicket.cpp
    src/ui/dialogs/TicketText.h
    include/ui/MainWindow.h
    src/ui/MainWindow.cpp
    src/ui/Workspace.cpp
    include/ui/DesignTokens.h
    include/ui/Theme.h
    src/ui/Theme.cpp
    include/ui/widgets/Banner.h
    src/ui/widgets/Banner.cpp
    src/ui/widgets/BannerLights.cpp
    include/ui/pages/DashboardPage.h
    src/ui/pages/DashboardPage.cpp
    include/ui/widgets/Sidebar.h
    src/ui/widgets/Sidebar.cpp
    include/ui/dialogs/SettingsDialog.h
    src/ui/dialogs/SettingsDialog.cpp
    include/ui/dialogs/TransferSearchDialog.h
    src/ui/dialogs/TransferSearchDialog.cpp
    src/ui/dialogs/TransferActions.cpp
    include/ui/dialogs/TrainSearchDialog.h
    src/ui/dialogs/TrainSearchDialog.cpp
    include/ui/dialogs/SeatInventoryDialog.h
    src/ui/dialogs/SeatInventoryDialog.cpp
    include/ui/widgets/InventoryMatrix.h
    src/ui/widgets/InventoryMatrix.cpp
    include/ui/widgets/JourneySeatPicker.h
    src/ui/widgets/JourneySeatPicker.cpp
    include/ui/widgets/JourneyScale.h
    src/ui/widgets/JourneyScale.cpp
    include/ui/widgets/RouteTimeline.h
    src/ui/widgets/RouteTimeline.cpp
    include/ui/widgets/IntervalStrip.h
    src/ui/widgets/IntervalStrip.cpp
    resources/resources.qrc
)
target_include_directories(rail_ui PUBLIC include)
target_link_libraries(rail_ui PUBLIC Qt6::Widgets rail_controller PRIVATE Qt6::Svg Qt6::Concurrent)

qt_add_executable(AuroraRail WIN32 MACOSX_BUNDLE main.cpp)
target_compile_definitions(AuroraRail PRIVATE RAIL_VERSION="${PROJECT_VERSION}")
target_link_libraries(AuroraRail PRIVATE rail_ui)
set_target_properties(AuroraRail PROPERTIES
    MACOSX_BUNDLE_BUNDLE_NAME "Aurora Rail"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.aurorarail.desktop"
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
)

if(APPLE)
    set(app_icon resources/icons/AuroraRail.icns)
    target_sources(AuroraRail PRIVATE ${app_icon})
    set_source_files_properties(${app_icon} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_target_properties(AuroraRail PROPERTIES MACOSX_BUNDLE_ICON_FILE AuroraRail.icns)
endif()

if(BUILD_TESTING)
    find_package(Qt6 6.5 REQUIRED COMPONENTS Test)
    add_subdirectory(tests)
endif()
