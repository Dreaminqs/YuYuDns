find_package(Qt6 6.5 REQUIRED COMPONENTS Test)

function(yuyu_add_test name)
    qt_add_executable(${name} ${name}.cpp ${ARGN})
    target_include_directories(${name} PRIVATE ${PROJECT_SOURCE_DIR}/src/core)
    target_link_libraries(${name} PRIVATE Qt6::Core Qt6::Network Qt6::Test advapi32 shell32 ole32)
    # Own directory: tests may place fake helper executables next to themselves
    set_target_properties(${name} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/bin)
    if(MSVC)
        target_compile_options(${name} PRIVATE /utf-8)
    endif()
    add_test(NAME ${name} COMMAND ${name})
endfunction()

yuyu_add_test(tst_ovpnsanitizer
    ${PROJECT_SOURCE_DIR}/src/core/OvpnSanitizer.cpp)
yuyu_add_test(tst_updatemanager
    ${PROJECT_SOURCE_DIR}/src/core/UpdateManager.h
    ${PROJECT_SOURCE_DIR}/src/core/UpdateManager.cpp
    ${PROJECT_SOURCE_DIR}/src/core/UpdateSecurity.cpp)
yuyu_add_test(tst_vpngatelist
    ${PROJECT_SOURCE_DIR}/src/core/VpnGateList.cpp
    ${PROJECT_SOURCE_DIR}/src/core/OvpnSanitizer.cpp)
yuyu_add_test(tst_winproxy
    ${PROJECT_SOURCE_DIR}/src/core/WinProxy.cpp)
target_link_libraries(tst_winproxy PRIVATE wininet)
yuyu_add_test(tst_httpproxybridge
    ${PROJECT_SOURCE_DIR}/src/core/HttpProxyBridge.h
    ${PROJECT_SOURCE_DIR}/src/core/HttpProxyBridge.cpp)
yuyu_add_test(tst_dnsengine
    ${PROJECT_SOURCE_DIR}/src/core/DnsEngine.h
    ${PROJECT_SOURCE_DIR}/src/core/DnsEngine.cpp
    ${PROJECT_SOURCE_DIR}/src/core/HttpProxyBridge.h
    ${PROJECT_SOURCE_DIR}/src/core/HttpProxyBridge.cpp
    ${PROJECT_SOURCE_DIR}/src/core/OvpnSanitizer.cpp
    ${PROJECT_SOURCE_DIR}/src/core/VpnGateList.cpp
    ${PROJECT_SOURCE_DIR}/src/core/WinProxy.cpp)
target_link_libraries(tst_dnsengine PRIVATE iphlpapi ws2_32 wininet comdlg32 user32)

# Stand-ins for the tunnel engines: they start, do nothing and exit on their own
foreach(engine usque ciadpi)
    add_executable(fake_${engine} WIN32 fake_engine.cpp)
    set_target_properties(fake_${engine} PROPERTIES
        OUTPUT_NAME ${engine}
        RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/bin)
    add_dependencies(tst_dnsengine fake_${engine})
endforeach()
