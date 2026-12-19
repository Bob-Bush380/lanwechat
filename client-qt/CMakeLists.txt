cmake_minimum_required(VERSION 3.25)
project(wechat-ui VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Network Qml Quick QuickControls2)
find_package(Qt6 QUIET COMPONENTS PrintSupport)

file(GLOB QML_SOURCES CONFIGURE_DEPENDS RELATIVE ${CMAKE_CURRENT_SOURCE_DIR}
    qml/*.qml
    qml/components/*.qml
)

add_executable(wechat-ui WIN32
    src/main.cpp
    src/ipc/ipc_client.hpp
    src/ipc/ipc_client.cpp
    src/app/app_controller.hpp
    src/app/app_controller.cpp
    src/app/app_util.hpp
    src/app/app_util.cpp
    src/app/icon_renderer.hpp
    src/app/icon_renderer.cpp
    src/app/models.hpp
    src/app/models.cpp
    src/app/ocr_engine.hpp
    src/app/ocr_engine.cpp
    src/app/providers.hpp
    src/app/providers.cpp
    src/app/theme_bridge.hpp
    src/app/theme_bridge.cpp
    resources/avatars.qrc
    resources/fonts.qrc
)

qt_add_resources(wechat-ui "app_qml" PREFIX "/" FILES ${QML_SOURCES})

target_include_directories(wechat-ui PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(wechat-ui PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Network
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
)

if (TARGET Qt6::PrintSupport)
    target_link_libraries(wechat-ui PRIVATE Qt6::PrintSupport)
    target_compile_definitions(wechat-ui PRIVATE LANWECHAT_HAS_PRINTSUPPORT=1)
endif()

if (WIN32)
    target_sources(wechat-ui PRIVATE resources/app.rc)
    target_compile_definitions(wechat-ui PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_link_libraries(wechat-ui PRIVATE dwmapi)
endif()

if (MSVC)
    target_compile_options(wechat-ui PRIVATE /utf-8 /permissive-)
endif()
