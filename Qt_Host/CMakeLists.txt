cmake_minimum_required(VERSION 3.16)

project(ESP32_Monitor VERSION 0.1 LANGUAGES CXX)

set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Network Charts)

set(PROJECT_SOURCES
        main.cpp
        mainwindow.cpp
        mainwindow.h
        mainwindow.ui
        mqttclient.cpp
        mqttclient.h
)

qt_add_executable(ESP32_Monitor
    MANUAL_FINALIZATION
    ${PROJECT_SOURCES}
    mqttworker.h mqttworker.cpp
    telemetry.h
    widgets.h
)

target_link_libraries(ESP32_Monitor PRIVATE
    Qt6::Widgets
    Qt6::Network
    Qt6::Charts
)

set_target_properties(ESP32_Monitor PROPERTIES
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
    MACOSX_BUNDLE TRUE
    WIN32_EXECUTABLE TRUE
)

qt_finalize_executable(ESP32_Monitor)