cmake_minimum_required(VERSION 3.20)
project(YuYuDNS VERSION 1.1.7 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

if(NOT Qt6_DIR AND EXISTS "C:/Qt/6.8.2/msvc2022_64/lib/cmake/Qt6")
    list(APPEND CMAKE_PREFIX_PATH "C:/Qt/6.8.2/msvc2022_64")
endif()

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Quick Qml QuickControls2 Network)

qt_standard_project_setup(REQUIRES 6.5)

if(POLICY QTP0004)
    qt_policy(SET QTP0004 NEW)
endif()

qt_add_executable(YuYuDNS
    WIN32
    src/main.cpp
    src/core/DnsEngine.h
    src/core/DnsEngine.cpp
    src/core/TrayManager.h
    src/core/TrayManager.cpp
    src/core/UpdateManager.h
    src/core/UpdateManager.cpp
    src/core/OvpnSanitizer.h
    src/core/OvpnSanitizer.cpp
    src/core/UpdateSecurity.h
    src/core/UpdateSecurity.cpp
    src/core/HttpProxyBridge.h
    src/core/HttpProxyBridge.cpp
    src/core/VpnGateList.h
    src/core/VpnGateList.cpp
    src/core/WinProxy.h
    src/core/WinProxy.cpp
    src/core/AdapterDns.h
    src/core/AdapterDns.cpp
    app.rc
)

set_source_files_properties(app.rc PROPERTIES
    OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/app.ico"
)

target_include_directories(YuYuDNS PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/core
)

set_source_files_properties(qml/Theme.qml qml/I18n.qml PROPERTIES
    QT_QML_SINGLETON_TYPE TRUE
)

qt_add_qml_module(YuYuDNS
    URI YuYuDNS
    VERSION 1.0
    RESOURCES
        assets/logo.png
        assets/header_logo.png
        assets/fonts/mplus_medium.ttf
        assets/fonts/mplus_bold.ttf
        assets/fonts/mplus_extrabold.ttf
        assets/fonts/yomogi_regular.ttf
        assets/fonts/dmmono_regular.ttf
        assets/fonts/dmmono_medium.ttf
    QML_FILES
        qml/Main.qml
        qml/Theme.qml
        qml/I18n.qml
)

set_target_properties(YuYuDNS PROPERTIES
    OUTPUT_NAME "YuYuDNS"
    WIN32_EXECUTABLE TRUE
)

target_link_libraries(YuYuDNS PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Quick
    Qt6::Qml
    Qt6::QuickControls2
    Qt6::Network
    iphlpapi
    ws2_32
    wininet
    comdlg32
    dwmapi
    advapi32
    shell32
    user32
)

if(MSVC)
    target_compile_options(YuYuDNS PRIVATE
        /utf-8
        $<$<CONFIG:Release>:/O2 /Ob2 /Oi /Ot /GL /GF /Gy /Gw>
    )
    target_link_options(YuYuDNS PRIVATE
        $<$<CONFIG:Release>:/LTCG /OPT:REF /OPT:ICF>
        /MANIFEST:EMBED
        "/MANIFESTUAC:level='requireAdministrator' uiAccess='false'"
    )
endif()

option(YUYU_BUILD_TESTS "Build unit tests" OFF)
if(YUYU_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
