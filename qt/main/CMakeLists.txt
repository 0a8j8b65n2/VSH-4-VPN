cmake_minimum_required(VERSION 3.21)
project(VSHVPN VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Svg)

include(GNUInstallDirs)

add_executable(VSHVPN
    main.cpp
    resources.qrc
    Theme.h
    Theme.cpp
    CoreClient.h
    CoreClient.cpp
    ConfigStore.h
    ConfigStore.cpp
    CountryData.h
    CountryData.cpp
    VlessLink.h
    VlessLink.cpp
    ConfigDialog.h
    ConfigDialog.cpp
    ConfigEditDialog.h
    ConfigEditDialog.cpp
    SettingsDialog.h
    SettingsDialog.cpp
    MainScreen/MainScreen.h
    MainScreen/MainScreen.cpp
    MainScreen/Components/ConnectButton.h
    MainScreen/Components/ConnectButton.cpp
    MainScreen/Components/ServerCard.h
    MainScreen/Components/ServerCard.cpp
    MainScreen/Components/TrafficCard.h
    MainScreen/Components/TrafficCard.cpp
)

set_target_properties(VSHVPN PROPERTIES OUTPUT_NAME vshvpn)

target_link_libraries(VSHVPN PRIVATE Qt6::Widgets Qt6::Svg)

target_include_directories(VSHVPN PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/MainScreen
    ${CMAKE_CURRENT_SOURCE_DIR}/MainScreen/Components
)

find_program(GO_EXECUTABLE go)
set(CORE_SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../core)
set(CORE_BINARY ${CMAKE_CURRENT_BINARY_DIR}/vshvpn-core)

if(GO_EXECUTABLE)
    file(GLOB CORE_GO_FILES CONFIGURE_DEPENDS ${CORE_SOURCE_DIR}/*.go)
    add_custom_command(
        OUTPUT ${CORE_BINARY}
        COMMAND ${GO_EXECUTABLE} build -o ${CORE_BINARY} .
        WORKING_DIRECTORY ${CORE_SOURCE_DIR}
        DEPENDS ${CORE_GO_FILES} ${CORE_SOURCE_DIR}/go.mod ${CORE_SOURCE_DIR}/go.sum
        COMMENT "Building vshvpn-core (Go)"
        VERBATIM
    )
    add_custom_target(vshvpn_core ALL DEPENDS ${CORE_BINARY})
    add_dependencies(VSHVPN vshvpn_core)
else()
    message(WARNING "Go not found: vshvpn-core will not be built")
endif()

install(TARGETS VSHVPN RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

if(GO_EXECUTABLE)
    install(PROGRAMS ${CORE_BINARY}
            DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/vshvpn
            RENAME vshvpn-core)
endif()

if(UNIX AND NOT APPLE)
    install(FILES resources/vshvpn.desktop
            DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
    install(FILES resources/vshvpn.svg
            DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
endif()
