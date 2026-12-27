cmake_minimum_required(VERSION 3.24)
project(PersonalPointer VERSION 2.4.0 LANGUAGES CXX)

set(PP_RELEASE_VERSION "${PROJECT_VERSION}-rc1")
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
option(BUILD_DESKTOP "Build the desktop application" ON)
set(PP_SDK "" CACHE PATH "Optional extracted RPM development headers")

include(CTest)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang" AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    include(CheckPIESupported)
    check_pie_supported(LANGUAGES CXX)
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
    add_compile_options(-fstack-protector-strong -Wformat=2 -Werror=format-security
        "$<$<CONFIG:Release>:-D_FORTIFY_SOURCE=3>"
        "-ffile-prefix-map=${CMAKE_CURRENT_SOURCE_DIR}=.")
    add_link_options(-Wl,-z,relro,-z,now,-z,noexecstack)
endif()
if(MSVC)
    add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:/utf-8;/permissive-;/W4;/Zc:__cplusplus;/EHsc>")
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()
if(WIN32 OR APPLE)
    add_compile_definitions(PP_NATIVE_DESKTOP)
endif()
find_package(Qt6 REQUIRED COMPONENTS Core)

add_library(pointer-core STATIC app/policy/Selection.cpp app/policy/ClassicGrid.cpp app/policy/HomeRowGrid.cpp
    app/config/ProfileStore.cpp app/config/Preferences.cpp app/policy/Interaction.cpp app/policy/HintKeys.cpp)
target_include_directories(pointer-core PUBLIC app)
target_link_libraries(pointer-core PUBLIC Qt6::Core)


if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_executable(pointer-core-test tests/tst_core.cpp)
    target_link_libraries(pointer-core-test PRIVATE pointer-core Qt6::Test)
    add_test(NAME core COMMAND pointer-core-test)
    add_executable(pointer-interaction-test tests/tst_interaction.cpp)
    target_link_libraries(pointer-interaction-test PRIVATE pointer-core Qt6::Test)
    add_test(NAME interaction COMMAND pointer-interaction-test)
endif()

if(BUILD_DESKTOP)
    set(pointer_ui
        app/Controller.cpp app/Controller.h
        app/ui/GridWindow.cpp app/ui/GridWindow.h
        app/ui/SettingsWindow.cpp app/ui/SettingsWindow.h app/ui/SettingsTheme.cpp
        app/ui/Practice.cpp app/ui/Practice.h
        app/ui/MotionPad.cpp app/ui/MotionPad.h
        app/ui/Appearance.cpp app/ui/Appearance.h)
    set(app_icon packaging/icons/128.png)
    set_source_files_properties("${app_icon}" PROPERTIES QT_RESOURCE_ALIAS personal-pointer.png)
endif()

if(BUILD_DESKTOP AND (WIN32 OR APPLE))
    include(packaging/native.cmake)
elseif(BUILD_DESKTOP)
    find_package(Qt6 6.11 REQUIRED COMPONENTS Gui Widgets DBus)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(WAYLAND REQUIRED IMPORTED_TARGET wayland-client xkbcommon)
    find_path(LAYER_INCLUDES LayerShellQt/Window HINTS "${PP_SDK}/usr/include" REQUIRED)
    find_path(KFA_INCLUDES KGlobalAccel HINTS "${PP_SDK}/usr/include/KF6/KGlobalAccel" PATH_SUFFIXES KF6/KGlobalAccel REQUIRED)
    find_path(EI_INCLUDES libei.h HINTS "${PP_SDK}/usr/include/libei-1.0" PATH_SUFFIXES libei-1.0 REQUIRED)
    find_library(LAYER_LIB NAMES LayerShellQtInterface libLayerShellQtInterface.so.6 REQUIRED)
    find_library(KFA_LIB NAMES KF6GlobalAccel libKF6GlobalAccel.so.6 REQUIRED)
    find_library(EI_LIB NAMES ei libei.so.1 REQUIRED)

    enable_language(C)
    find_program(WAYLAND_SCANNER wayland-scanner REQUIRED)
    set(protocol "${CMAKE_CURRENT_SOURCE_DIR}/protocols/wlr-virtual-pointer-unstable-v1.xml")
    add_custom_command(OUTPUT virtual-pointer-client.h virtual-pointer-protocol.c
        COMMAND "${WAYLAND_SCANNER}" client-header "${protocol}" virtual-pointer-client.h
        COMMAND "${WAYLAND_SCANNER}" private-code "${protocol}" virtual-pointer-protocol.c
        DEPENDS "${protocol}" VERBATIM)
    add_library(pointer-desktop STATIC
        virtual-pointer-client.h virtual-pointer-protocol.c
        app/wayland/NiriPointer.cpp app/wayland/NiriPointer.h
        ${pointer_ui}
        app/kde/ControlState.cpp app/kde/ControlState.h
        app/kde/GlobalShortcut.cpp app/kde/GlobalShortcut.h
        app/kde/KWinSnapshot.cpp app/kde/KWinSnapshot.h
        app/kde/HintSession.cpp app/kde/HintSession.h
        app/kde/PointerSession.cpp app/kde/PointerSession.h
        app/ui/CapsState.cpp app/ui/CapsState.h)
    target_include_directories(pointer-desktop PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
    target_include_directories(pointer-desktop SYSTEM PRIVATE "${LAYER_INCLUDES}" "${KFA_INCLUDES}" "${EI_INCLUDES}")
    target_link_libraries(pointer-desktop PUBLIC pointer-core Qt6::Widgets Qt6::DBus PkgConfig::WAYLAND
        "${LAYER_LIB}" "${KFA_LIB}" "${EI_LIB}")
    add_executable(personal-pointer app/main.cpp)
    target_compile_definitions(personal-pointer PRIVATE PP_VERSION="${PP_RELEASE_VERSION}")
    target_link_libraries(personal-pointer PRIVATE pointer-desktop)
    qt_add_resources(personal-pointer "brand" PREFIX "/brand" FILES "${app_icon}")

    install(TARGETS personal-pointer RUNTIME DESTINATION bin)
    configure_file(packaging/window-snapshot.js window-snapshot.js COPYONLY)
    file(SHA256 "${CMAKE_CURRENT_SOURCE_DIR}/packaging/window-snapshot.js" snapshot_hash)
    set_source_files_properties(app/kde/KWinSnapshot.cpp PROPERTIES
        COMPILE_DEFINITIONS "PP_SNAPSHOT_HASH=\"${snapshot_hash}\"")
    install(FILES packaging/window-snapshot.js packaging/autostart.desktop DESTINATION share/personal-pointer)
    install(FILES packaging/chapehzad.py packaging/niri.kdl DESTINATION share/personal-pointer)
    install(DIRECTORY packaging/xkb/ DESTINATION share/personal-pointer/xkb)
    install(FILES packaging/local.nima.PersonalPointer.desktop DESTINATION share/applications)
    foreach(size IN ITEMS 16 24 32 48 64 128 256 512)
        install(FILES "packaging/icons/${size}.png"
                DESTINATION "share/icons/hicolor/${size}x${size}/apps"
                RENAME local.nima.PersonalPointer.png)
    endforeach()

    if(BUILD_TESTING)
        add_test(NAME version COMMAND personal-pointer --version)
        add_test(NAME help COMMAND personal-pointer --help)
        set_tests_properties(version help PROPERTIES TIMEOUT 5 ENVIRONMENT "QT_QPA_PLATFORM=unavailable")
        set_tests_properties(version PROPERTIES PASS_REGULAR_EXPRESSION "personal-pointer ${PP_RELEASE_VERSION}")
        set_tests_properties(help PROPERTIES PASS_REGULAR_EXPRESSION "--preview")
        add_executable(pointer-settings-test tests/tst_settings.cpp)
        target_compile_definitions(pointer-settings-test PRIVATE PP_VERSION="${PP_RELEASE_VERSION}"
            PP_TEST_ICON="${CMAKE_CURRENT_SOURCE_DIR}/packaging/icons/128.png")
        target_link_libraries(pointer-settings-test PRIVATE pointer-desktop Qt6::Test)
        add_test(NAME settings COMMAND pointer-settings-test)
        set_tests_properties(settings PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)

        add_executable(pointer-niri-test tests/tst_niri.cpp)
        target_link_libraries(pointer-niri-test PRIVATE pointer-desktop Qt6::Test)

        add_executable(pointer-live-overlay-test tests/live_overlay.cpp)
        target_link_libraries(pointer-live-overlay-test PRIVATE pointer-desktop)

        add_executable(pointer-test-target tests/target_window.cpp)
        target_include_directories(pointer-test-target PRIVATE app "${EI_INCLUDES}")
        target_link_libraries(pointer-test-target PRIVATE pointer-desktop)

        find_path(EIS_INCLUDES libeis.h HINTS "${PP_SDK}/usr/include/libei-1.0" PATH_SUFFIXES libei-1.0 REQUIRED)
        find_library(EIS_LIB NAMES eis libeis.so.1 REQUIRED)
        find_program(DBUS_RUN_SESSION dbus-run-session REQUIRED)
        add_executable(pointer-portal-test tests/tst_portal.cpp)
        target_include_directories(pointer-portal-test PRIVATE app "${EI_INCLUDES}" "${EIS_INCLUDES}")
        target_link_libraries(pointer-portal-test PRIVATE pointer-desktop Qt6::Test "${EIS_LIB}")
        add_test(NAME portal COMMAND "${DBUS_RUN_SESSION}" -- "${CMAKE_COMMAND}" -E env
            QT_QPA_PLATFORM=offscreen PP_PORTAL_TEST_PRIVATE_BUS=1 $<TARGET_FILE:pointer-portal-test>)
        set_tests_properties(portal PROPERTIES TIMEOUT 30)
    endif()
endif()
