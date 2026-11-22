cmake_minimum_required(VERSION 3.21)
project(VSHVPN LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets)

add_executable(VSHVPN
    main.cpp
    resources.qrc
    MainScreen/MainScreen.h
    MainScreen/MainScreen.cpp
    MainScreen/Components/ConnectButton.h
    MainScreen/Components/ConnectButton.cpp
    MainScreen/Components/ServerCard.h
    MainScreen/Components/ServerCard.cpp
    MainScreen/Components/TrafficCard.h
    MainScreen/Components/TrafficCard.cpp
)

target_link_libraries(VSHVPN PRIVATE Qt6::Widgets)

target_include_directories(VSHVPN PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/MainScreen
    ${CMAKE_CURRENT_SOURCE_DIR}/MainScreen/Components
)
