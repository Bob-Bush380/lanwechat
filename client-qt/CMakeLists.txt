cmake_minimum_required(VERSION 3.22)
project(wechat-ui VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Network)
find_package(Qt6 QUIET COMPONENTS PrintSupport)

add_executable(wechat-ui WIN32
    src/main.cpp
    src/ipc/ipc_client.hpp
    src/ipc/ipc_client.cpp
    src/ui/ui_common.hpp
    src/ui/ui_common.cpp
    src/ui/models.hpp
    src/ui/models.cpp
    src/ui/chat_widgets.hpp
    src/ui/chat_widgets.cpp
    src/ui/login_window.hpp
    src/ui/login_window.cpp
    src/ui/overlays.hpp
    src/ui/overlays.cpp
    src/ui/main_window.hpp
    src/ui/main_window.cpp
    src/third_party/qrcodegen/qrcodegen.cpp
    src/third_party/qrcodegen/qrcodegen.hpp
    resources/avatars.qrc
)

target_include_directories(wechat-ui PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(wechat-ui PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Network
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
