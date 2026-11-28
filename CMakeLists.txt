cmake_minimum_required(VERSION 3.16)
project(gm_mcp LANGUAGES CXX VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# GMod binary-module targets: linux32, linux64, win32, win64
set(GM_MCP_TARGET "auto" CACHE STRING "GMod module target: auto, linux32, linux64, win32, win64")
set_property(CACHE GM_MCP_TARGET PROPERTY STRINGS auto linux32 linux64 win32 win64)

if(GM_MCP_TARGET STREQUAL "auto")
    if(WIN32 OR CMAKE_SYSTEM_NAME STREQUAL "Windows")
        if(CMAKE_SIZEOF_VOID_P EQUAL 8)
            set(GM_MCP_TARGET_RESOLVED "win64")
        else()
            set(GM_MCP_TARGET_RESOLVED "win32")
        endif()
    elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux" OR CMAKE_SYSTEM_NAME MATCHES ".*Linux.*")
        if(CMAKE_SIZEOF_VOID_P EQUAL 8)
            set(GM_MCP_TARGET_RESOLVED "linux64")
        else()
            set(GM_MCP_TARGET_RESOLVED "linux32")
        endif()
    else()
        message(FATAL_ERROR
            "Unsupported host '${CMAKE_SYSTEM_NAME}'. "
            "Set -DGM_MCP_TARGET=linux32|linux64|win32|win64")
    endif()
else()
    set(GM_MCP_TARGET_RESOLVED "${GM_MCP_TARGET}")
endif()

if(GM_MCP_TARGET_RESOLVED STREQUAL "linux32")
    set(GM_MCP_PLATFORM_SUFFIX "linux")
    set(GM_MCP_IS_WINDOWS FALSE)
elseif(GM_MCP_TARGET_RESOLVED STREQUAL "linux64")
    set(GM_MCP_PLATFORM_SUFFIX "linux64")
    set(GM_MCP_IS_WINDOWS FALSE)
elseif(GM_MCP_TARGET_RESOLVED STREQUAL "win32")
    set(GM_MCP_PLATFORM_SUFFIX "win32")
    set(GM_MCP_IS_WINDOWS TRUE)
elseif(GM_MCP_TARGET_RESOLVED STREQUAL "win64")
    set(GM_MCP_PLATFORM_SUFFIX "win64")
    set(GM_MCP_IS_WINDOWS TRUE)
else()
    message(FATAL_ERROR
        "Invalid GM_MCP_TARGET='${GM_MCP_TARGET_RESOLVED}'. "
        "Expected auto, linux32, linux64, win32, or win64")
endif()

include(CheckIPOSupported)
check_ipo_supported(RESULT gm_mcp_ipo_supported OUTPUT gm_mcp_ipo_error)

add_library(nlohmann_json INTERFACE)
target_include_directories(nlohmann_json INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party"
)
add_library(nlohmann_json::nlohmann_json ALIAS nlohmann_json)

set(GM_MCP_SOURCES
    src/mcp.cpp
    src/bridge.cpp
    src/protocol.cpp
    src/lua_api.cpp
)

function(gm_mcp_add_module target_name output_name)
    add_library(${target_name} SHARED ${GM_MCP_SOURCES})
    target_include_directories(${target_name} PRIVATE src)
    target_link_libraries(${target_name} PRIVATE nlohmann_json::nlohmann_json)
    target_compile_definitions(${target_name} PRIVATE
        "GM_MCP_TARGET_${GM_MCP_TARGET_RESOLVED}=1"
        ${ARGN}
    )
    set_target_properties(${target_name} PROPERTIES
        PREFIX ""
        OUTPUT_NAME "${output_name}"
        SUFFIX ".dll"
    )

    if(GM_MCP_IS_WINDOWS)
        target_link_libraries(${target_name} PRIVATE ws2_32)
        if(MSVC)
            set_property(TARGET ${target_name} PROPERTY
                MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
        elseif(MINGW OR CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
            target_link_options(${target_name} PRIVATE
                -static-libgcc
                -static-libstdc++
                -static
            )
        endif()
    else()
        set_target_properties(${target_name} PROPERTIES
            CXX_VISIBILITY_PRESET hidden
            VISIBILITY_INLINES_HIDDEN ON
        )
        target_link_libraries(${target_name} PRIVATE ${CMAKE_DL_LIBS} pthread)
    endif()

    if(NOT MSVC)
        target_compile_options(${target_name} PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    if(gm_mcp_ipo_supported)
        set_property(TARGET ${target_name} PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
    endif()

    install(TARGETS ${target_name}
        RUNTIME DESTINATION lib
        LIBRARY DESTINATION lib
    )
endfunction()

set(server_module_name "gmsv_mcp_${GM_MCP_PLATFORM_SUFFIX}")
set(client_module_name "gmcl_mcp_${GM_MCP_PLATFORM_SUFFIX}")
message(STATUS "mcp modules: ${server_module_name}.dll + ${client_module_name}.dll")

gm_mcp_add_module(mcp_module "${server_module_name}" GM_MCP_SERVER=1)
gm_mcp_add_module(mcp_client_module "${client_module_name}" GM_MCP_CLIENT=1)

option(GM_MCP_BUILD_TESTS "Build protocol unit tests and bridge harness" ON)

if(GM_MCP_BUILD_TESTS AND NOT GM_MCP_IS_WINDOWS)
    add_library(gm_mcp_bridge_core STATIC
        src/bridge.cpp
        src/protocol.cpp
    )
    target_include_directories(gm_mcp_bridge_core PUBLIC src)
    target_link_libraries(gm_mcp_bridge_core PUBLIC nlohmann_json::nlohmann_json pthread)
    target_compile_options(gm_mcp_bridge_core PRIVATE -Wall -Wextra -Wpedantic)

    add_executable(protocol_test tests/protocol_test.cpp)
    target_link_libraries(protocol_test PRIVATE gm_mcp_bridge_core)

    add_executable(bridge_harness tests/bridge_harness.cpp)
    target_link_libraries(bridge_harness PRIVATE gm_mcp_bridge_core)

    enable_testing()
    add_test(NAME protocol_test COMMAND protocol_test)
    add_test(
        NAME bridge_contract
        COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tests/bridge_contract.py
    )
    set_tests_properties(bridge_contract PROPERTIES
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
        ENVIRONMENT "GM_MCP_BRIDGE_HARNESS=$<TARGET_FILE:bridge_harness>"
    )
endif()
