cmake_minimum_required(VERSION 3.16)

project(ThreadViz VERSION 0.1 LANGUAGES CXX)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Widgets)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Widgets)

# Programs, scheduler and checker (Qt Core only), shared by the app and the tests
set(CORE_SOURCES
    core/program.cpp
    core/program.h
    core/examples.cpp
    core/examples.h
    core/scheduler.cpp
    core/scheduler.h
    core/simulation.cpp
    core/simulation.h
    core/checker.cpp
    core/checker.h
    core/stategraph.cpp
    core/stategraph.h
    core/progressmap.cpp
    core/progressmap.h
)

# The window, shared by the app and its test
set(WINDOW_SOURCES
    mainwindow.cpp
    mainwindow.h
    threadview.cpp
    threadview.h
    mapview.cpp
    mapview.h
    stepsview.cpp
    stepsview.h
    compareview.cpp
    compareview.h
    codeview.cpp
    codeview.h
    codedrawer.cpp
    codedrawer.h
    palette.h
    ${CORE_SOURCES}
    resources/resource.qrc
)

set(PROJECT_SOURCES main.cpp ${WINDOW_SOURCES})

if(${QT_VERSION_MAJOR} GREATER_EQUAL 6)
    qt_add_executable(ThreadViz MANUAL_FINALIZATION ${PROJECT_SOURCES})
else()
    add_executable(ThreadViz ${PROJECT_SOURCES})
endif()

target_include_directories(ThreadViz PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ThreadViz PRIVATE Qt${QT_VERSION_MAJOR}::Widgets)

set_target_properties(ThreadViz PROPERTIES
    MACOSX_BUNDLE TRUE
    WIN32_EXECUTABLE TRUE
)

if(QT_VERSION_MAJOR EQUAL 6)
    qt_finalize_executable(ThreadViz)
endif()

# --- Tests: cmake --build <dir> && ctest --test-dir <dir> --output-on-failure ---
option(THREADVIZ_BUILD_TESTS "Build the tests" ON)
if(THREADVIZ_BUILD_TESTS)
    enable_testing()
    find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Test)
    add_executable(tst_core tests/tst_core.cpp ${CORE_SOURCES})
    target_include_directories(tst_core PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(tst_core PRIVATE
        Qt${QT_VERSION_MAJOR}::Core Qt${QT_VERSION_MAJOR}::Test)
    add_test(NAME tst_core COMMAND tst_core)

    add_executable(tst_window tests/tst_window.cpp ${WINDOW_SOURCES})
    target_include_directories(tst_window PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(tst_window PRIVATE
        Qt${QT_VERSION_MAJOR}::Widgets Qt${QT_VERSION_MAJOR}::Test)
    add_test(NAME tst_window COMMAND tst_window)
    set_tests_properties(tst_window PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()
