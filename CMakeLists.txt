cmake_minimum_required(VERSION 3.20)
project(linmerge VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Concurrent Test)

add_library(winmerge_core STATIC
    src/DiffEngine.cpp
    src/DirCompareEngine.cpp
    src/ColorScheme.cpp
)
target_include_directories(winmerge_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(winmerge_core PUBLIC Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Concurrent)

add_executable(linmerge
    src/main.cpp
    src/MainWindow.cpp
    src/FileDiffWidget.cpp
    src/DirDiffWidget.cpp
    src/ImageDiffWidget.cpp
    src/HexDiffWidget.cpp
    src/ThreeWayDiffWidget.cpp
    src/ThreeWayDirDiffWidget.cpp
    src/TableDiffWidget.cpp
    src/PaneHeaderBar.cpp
    resources.qrc
)
target_link_libraries(linmerge PRIVATE winmerge_core Qt6::Widgets)

enable_testing()
add_executable(test_diff_engine tests/test_diff_engine.cpp)
target_link_libraries(test_diff_engine PRIVATE winmerge_core Qt6::Test)
add_test(NAME DiffEngineTests COMMAND test_diff_engine)

install(TARGETS linmerge RUNTIME DESTINATION bin)
