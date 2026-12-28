cmake_minimum_required(VERSION 3.25)

project(Donya VERSION 2.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(DONYA_ENABLE_DEV_SERVER "Load the loopback Vite development server" OFF)
option(DONYA_BUILD_TESTS "Build native unit tests" ON)
option(DONYA_ENABLE_WEBENGINE_TESTS "Register GUI-dependent WebEngine integration tests" OFF)

find_package(Qt6 6.12 REQUIRED COMPONENTS
    Core
    Gui
    Widgets
    WebEngineCore
    WebEngineWidgets
    WebChannel
)
find_package(spdlog CONFIG REQUIRED)

qt_standard_project_setup()

set(DONYA_FRONTEND_DIR "${CMAKE_CURRENT_SOURCE_DIR}/frontend")
set(DONYA_FRONTEND_DIST "${DONYA_FRONTEND_DIR}/dist")

if(NOT EXISTS "${DONYA_FRONTEND_DIR}/node_modules/.bin/vite")
    message(FATAL_ERROR
        "Frontend dependencies are missing. Run `npm ci` in ${DONYA_FRONTEND_DIR}."
    )
endif()

set(DONYA_FRONTEND_QRC "${CMAKE_CURRENT_BINARY_DIR}/frontend_assets.qrc")
add_custom_target(frontend_build
    COMMAND npm run build
    COMMAND "${CMAKE_COMMAND}"
        "-DDONYA_FRONTEND_DIST=${DONYA_FRONTEND_DIST}"
        "-DDONYA_OUTPUT_QRC=${DONYA_FRONTEND_QRC}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/GenerateFrontendResources.cmake"
    BYPRODUCTS "${DONYA_FRONTEND_QRC}"
    WORKING_DIRECTORY "${DONYA_FRONTEND_DIR}"
    COMMENT "Building the React frontend and generating Qt resources"
    VERBATIM
)
set_source_files_properties("${DONYA_FRONTEND_QRC}" PROPERTIES GENERATED TRUE)

execute_process(
    COMMAND git rev-parse --short HEAD
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    OUTPUT_VARIABLE DONYA_GIT_REVISION
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET
)
if(NOT DONYA_GIT_REVISION)
    set(DONYA_GIT_REVISION "working-tree")
endif()
execute_process(
    COMMAND git status --porcelain
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    OUTPUT_VARIABLE DONYA_GIT_STATUS
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET
)
if(DONYA_GIT_STATUS)
    string(APPEND DONYA_GIT_REVISION "-dirty")
endif()

qt_add_executable(Donya
    include/donya/application/main_window.h
    include/donya/bridge/web_channel_bridge.h
    include/donya/desktop/application_page.h
    include/donya/desktop/web_engine_host.h
    src/main.cpp
    src/application/logging.cpp
    src/application/main_window.cpp
    src/bridge/protocol.cpp
    src/bridge/web_channel_bridge.cpp
    src/desktop/application_page.cpp
    src/desktop/web_engine_host.cpp
    src/services/system_service.cpp
    "${DONYA_FRONTEND_QRC}"
)

target_include_directories(Donya PRIVATE include)
if(CMAKE_CXX_COMPILER_ID MATCHES "AppleClang|Clang|GNU")
    target_compile_options(Donya PRIVATE -Wall -Wextra -Wpedantic)
endif()
target_link_libraries(Donya PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::WebEngineCore
    Qt6::WebEngineWidgets
    Qt6::WebChannel
    spdlog::spdlog
)
target_compile_definitions(Donya PRIVATE
    DONYA_APP_VERSION="${PROJECT_VERSION}"
    DONYA_BUILD_VERSION="${PROJECT_VERSION}+${DONYA_GIT_REVISION}"
    DONYA_ENABLE_DEV_SERVER=$<BOOL:${DONYA_ENABLE_DEV_SERVER}>
)
set_target_properties(Donya PROPERTIES
    AUTORCC ON
    MACOSX_BUNDLE TRUE
    MACOSX_BUNDLE_GUI_IDENTIFIER "io.github.irvaniamirali.donya"
    MACOSX_BUNDLE_BUNDLE_NAME "Donya"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
)

add_dependencies(Donya frontend_build)

include(CTest)
if(BUILD_TESTING AND DONYA_BUILD_TESTS)
    find_package(Catch2 3 CONFIG REQUIRED)
    include(Catch)

    add_executable(donya_protocol_tests
        tests/native/bridge_protocol_tests.cpp
        src/bridge/protocol.cpp
        src/services/system_service.cpp
    )
    target_include_directories(donya_protocol_tests PRIVATE include)
    if(CMAKE_CXX_COMPILER_ID MATCHES "AppleClang|Clang|GNU")
        target_compile_options(donya_protocol_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    target_link_libraries(donya_protocol_tests PRIVATE
        Catch2::Catch2WithMain
        Qt6::Core
    )
    catch_discover_tests(donya_protocol_tests)
endif()

if(BUILD_TESTING AND DONYA_ENABLE_WEBENGINE_TESTS)
    add_test(NAME donya_webchannel_integration
        COMMAND $<TARGET_FILE:Donya> --smoke-test
    )
    set_tests_properties(donya_webchannel_integration PROPERTIES TIMEOUT 30)
endif()
