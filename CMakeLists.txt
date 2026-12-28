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
    Multimedia
    Sql
)
find_package(PkgConfig REQUIRED)
pkg_check_modules(FFMPEG REQUIRED IMPORTED_TARGET
    libavformat
    libavcodec
    libavutil
    libswresample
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

add_library(donya_audio STATIC
    include/donya/audio/audio_buffer.h
    include/donya/audio/audio_decoder.h
    include/donya/audio/audio_engine.h
    include/donya/audio/audio_output.h
    include/donya/audio/audio_types.h
    src/audio/audio_buffer.cpp
    src/audio/audio_decoder.cpp
    src/audio/audio_engine.cpp
    src/audio/audio_output.cpp
    src/audio/audio_types.cpp
)
target_include_directories(donya_audio
    PUBLIC include
)
if(CMAKE_CXX_COMPILER_ID MATCHES "AppleClang|Clang|GNU")
    target_compile_options(donya_audio PRIVATE -Wall -Wextra -Wpedantic)
endif()
target_link_libraries(donya_audio
    PUBLIC Qt6::Core Qt6::Multimedia
    PRIVATE PkgConfig::FFMPEG spdlog::spdlog
)

pkg_check_modules(TAGLIB REQUIRED IMPORTED_TARGET taglib)
add_library(donya_metadata STATIC
    include/donya/metadata/artwork_store.h
    include/donya/metadata/database_manager.h
    include/donya/metadata/metadata_extractor.h
    include/donya/metadata/metadata_types.h
    include/donya/metadata/track_repository.h
    include/donya/services/metadata_service.h
    src/metadata/migration_catalog.h
    src/services/metadata_worker.h
    src/metadata/artwork_store.cpp
    src/metadata/database_manager.cpp
    src/metadata/metadata_extractor.cpp
    src/metadata/metadata_types.cpp
    src/metadata/migration_catalog.cpp
    src/metadata/track_repository.cpp
    src/services/metadata_service.cpp
    src/services/metadata_worker.cpp
)
target_include_directories(donya_metadata PUBLIC include)
target_link_libraries(donya_metadata
    PUBLIC Qt6::Core Qt6::Gui Qt6::Sql
    PRIVATE PkgConfig::TAGLIB spdlog::spdlog
)
if(CMAKE_CXX_COMPILER_ID MATCHES "AppleClang|Clang|GNU")
    target_compile_options(donya_metadata PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_library(donya_library STATIC
    include/donya/library/library_repository.h
    include/donya/library/library_types.h
    include/donya/services/music_library_service.h
    src/library/library_repository.cpp
    src/library/library_types.cpp
    src/services/library_worker.h
    src/services/library_worker.cpp
    src/services/music_library_service.cpp
)
target_include_directories(donya_library PUBLIC include)
target_link_libraries(donya_library
    PUBLIC Qt6::Core donya_audio donya_metadata
    PRIVATE spdlog::spdlog
)
if(CMAKE_CXX_COMPILER_ID MATCHES "AppleClang|Clang|GNU")
    target_compile_options(donya_library PRIVATE -Wall -Wextra -Wpedantic)
endif()

qt_add_executable(Donya
    include/donya/application/main_window.h
    include/donya/bridge/web_channel_bridge.h
    include/donya/desktop/application_page.h
    include/donya/desktop/web_engine_host.h
    include/donya/services/audio_service.h
    include/donya/services/service_result.h
    src/main.cpp
    src/application/logging.cpp
    src/application/main_window.cpp
    src/bridge/protocol.cpp
    src/bridge/web_channel_bridge.cpp
    src/desktop/application_page.cpp
    src/desktop/web_engine_host.cpp
    src/services/audio_service.cpp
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
    donya_audio
    donya_metadata
    donya_library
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
        src/services/audio_service.cpp
        src/services/system_service.cpp
        include/donya/services/audio_service.h
        include/donya/services/service_result.h
    )
    target_include_directories(donya_protocol_tests PRIVATE include)
    if(CMAKE_CXX_COMPILER_ID MATCHES "AppleClang|Clang|GNU")
        target_compile_options(donya_protocol_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    target_link_libraries(donya_protocol_tests PRIVATE
        Catch2::Catch2WithMain
        donya_audio
        Qt6::Core
    )
    catch_discover_tests(donya_protocol_tests)

    add_executable(donya_metadata_tests
        tests/metadata/metadata_test_main.cpp
        tests/metadata/metadata_tests.cpp
    )
    target_compile_definitions(donya_metadata_tests PRIVATE
        DONYA_METADATA_FIXTURE_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/tests/metadata/fixtures\"
    )
    target_link_libraries(donya_metadata_tests PRIVATE
        Catch2::Catch2
        donya_metadata
    )
    if(CMAKE_CXX_COMPILER_ID MATCHES "AppleClang|Clang|GNU")
        target_compile_options(donya_metadata_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    catch_discover_tests(donya_metadata_tests)

    add_executable(donya_library_tests
        tests/library/library_tests.cpp
        tests/metadata/metadata_test_main.cpp
    )
    target_compile_definitions(donya_library_tests PRIVATE
        DONYA_METADATA_FIXTURE_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/tests/metadata/fixtures\"
    )
    target_link_libraries(donya_library_tests PRIVATE
        Catch2::Catch2
        donya_library
    )
    if(CMAKE_CXX_COMPILER_ID MATCHES "AppleClang|Clang|GNU")
        target_compile_options(donya_library_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    catch_discover_tests(donya_library_tests)

    add_executable(donya_audio_tests tests/audio/audio_tests.cpp)
    target_compile_definitions(donya_audio_tests PRIVATE
        DONYA_AUDIO_FIXTURE_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/tests/audio/fixtures\"
    )
    target_link_libraries(donya_audio_tests PRIVATE
        Catch2::Catch2WithMain
        donya_audio
    )
    if(CMAKE_CXX_COMPILER_ID MATCHES "AppleClang|Clang|GNU")
        target_compile_options(donya_audio_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    catch_discover_tests(donya_audio_tests)
endif()

if(BUILD_TESTING AND DONYA_ENABLE_WEBENGINE_TESTS)
    add_test(NAME donya_webchannel_integration
        COMMAND $<TARGET_FILE:Donya> --smoke-test
    )
    set_tests_properties(donya_webchannel_integration PROPERTIES TIMEOUT 30)
endif()
