cmake_minimum_required(VERSION 3.25)
project(ai-selection VERSION 0.1.15 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
add_compile_options(-Wall -Wextra -Wpedantic)
find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Widgets Network DBus LinguistTools)
find_package(Dtk6Widget REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(ATSPI REQUIRED IMPORTED_TARGET atspi-2 gio-2.0)
pkg_check_modules(X11_HOOK REQUIRED IMPORTED_TARGET x11 xtst xfixes)
pkg_check_modules(XCB REQUIRED IMPORTED_TARGET xcb xcb-xfixes xcb-res)
pkg_check_modules(SECRET REQUIRED IMPORTED_TARGET libsecret-1)
find_package(Fcitx5Core 5.1.12 REQUIRED)
include(GNUInstallDirs)
add_library(selection-fcitx-bridge STATIC src/fcitx-bridge/bridge.cpp src/fcitx-bridge/bridge.h)
set_target_properties(selection-fcitx-bridge PROPERTIES AUTOMOC OFF POSITION_INDEPENDENT_CODE ON)
target_link_libraries(selection-fcitx-bridge PUBLIC Fcitx5::Core)
target_include_directories(selection-fcitx-bridge PUBLIC src)
add_library(ai-selection-fcitx MODULE src/fcitx-bridge/factory.cpp)
set_target_properties(ai-selection-fcitx PROPERTIES AUTOMOC OFF)
target_link_libraries(ai-selection-fcitx PRIVATE selection-fcitx-bridge)
add_library(selection-core STATIC
    src/diagnostics/logging.cpp src/diagnostics/logging.h
    src/domain/contracts.cpp src/domain/contracts.h
    src/domain/featurepreferences.cpp src/domain/featurepreferences.h
    src/domain/processidentity.cpp src/domain/processidentity.h
    src/ipc/channel.cpp src/ipc/channel.h)
target_include_directories(selection-core PUBLIC src)
target_link_libraries(selection-core PUBLIC Qt6::Core Qt6::Network)
add_library(selection-ai STATIC src/ai/conversation.cpp src/ai/conversation.h
    src/ai/ollamaprovider.cpp src/ai/ollamaprovider.h
    src/ai/openaiprovider.cpp src/ai/openaiprovider.h)
target_link_libraries(selection-ai PUBLIC selection-core)
add_library(selection-accessibility STATIC src/selection-agent/accessibility.cpp src/selection-agent/accessibility.h)
target_link_libraries(selection-accessibility PUBLIC selection-core PkgConfig::ATSPI)
add_executable(ai-selection-agent src/selection-agent/main.cpp
    src/selection-agent/fcitxwriter.cpp src/selection-agent/fcitxwriter.h
    src/selection-agent/primaryselection.cpp src/selection-agent/primaryselection.h
    src/selection-agent/x11selectionsource.cpp src/selection-agent/x11selectionsource.h
    src/selection-agent/agent.cpp src/selection-agent/agent.h
    src/selection-agent/x11gesture.cpp src/selection-agent/x11gesture.h)
target_link_libraries(ai-selection-agent PRIVATE selection-core selection-accessibility Qt6::DBus PkgConfig::XCB PkgConfig::X11_HOOK)
add_library(selection-ui STATIC src/ui/selectionmenu.cpp src/ui/selectionmenu.h
    src/ui/featuresettings.cpp src/ui/featuresettings.h src/ui/selectionanchor.cpp src/ui/selectionanchor.h
    src/ui/resultpanel.cpp src/ui/resultpanel.h src/ui/applicationinit.cpp src/ui/applicationinit.h)
target_link_libraries(selection-ui PUBLIC selection-core Qt6::Widgets Dtk6::Widget)
qt_add_translation(translation_files translations/ai-selection_en_US.ts)
set_source_files_properties(${translation_files} PROPERTIES GENERATED TRUE)
qt_add_resources(selection-ui translations PREFIX "/i18n" BASE "${CMAKE_CURRENT_BINARY_DIR}" FILES ${translation_files})
set(application_icon_sizes 16 24 32 48 64 128 256 512)
set(application_icons)
foreach(icon_size IN LISTS application_icon_sizes)
    list(APPEND application_icons ${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/${icon_size}x${icon_size}/ai-selection.png)
endforeach()
qt_add_resources(selection-ui application_icon PREFIX "/icons" BASE "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons" FILES ${application_icons})
add_library(selection-app-support STATIC src/app/appidentity.cpp src/app/appidentity.h)
target_link_libraries(selection-app-support PUBLIC selection-core PkgConfig::XCB)
add_executable(ai-selection src/app/main.cpp src/app/controller.cpp src/app/controller.h
    src/app/credentials.cpp src/app/credentials.h src/app/startup.cpp src/app/startup.h)
target_compile_definitions(ai-selection PRIVATE SELECTION_VERSION="${PROJECT_VERSION}")
target_link_libraries(ai-selection PRIVATE selection-ui selection-app-support selection-ai Dtk6::Widget Qt6::DBus PkgConfig::SECRET)
include(CTest)
option(SELECTION_ENABLE_DESKTOP_TESTS "Run synthetic desktop checks with Xephyr and a private D-Bus" OFF)
if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    find_program(DBUS_RUN_SESSION_PROGRAM dbus-run-session REQUIRED)
    find_program(GNOME_KEYRING_DAEMON_PROGRAM gnome-keyring-daemon REQUIRED)
    add_executable(fcitx-bridge-fixture tests/integration/fcitx_bridge_fixture.cpp)
    set_target_properties(fcitx-bridge-fixture PROPERTIES AUTOMOC OFF)
    target_link_libraries(fcitx-bridge-fixture PRIVATE selection-fcitx-bridge)
    add_executable(fcitx-writeback-tests tests/integration/fcitx_writeback_tests.cpp
        src/selection-agent/fcitxwriter.cpp src/selection-agent/fcitxwriter.h)
    target_include_directories(fcitx-writeback-tests PRIVATE src)
    target_link_libraries(fcitx-writeback-tests PRIVATE selection-core Qt6::DBus Qt6::Test)
    add_test(NAME fcitx-writeback COMMAND ${DBUS_RUN_SESSION_PROGRAM} --
        $<TARGET_FILE:fcitx-writeback-tests> $<TARGET_FILE:fcitx-bridge-fixture>)
    set_tests_properties(fcitx-writeback PROPERTIES TIMEOUT 40)
    add_executable(fcitx-capture-diagnostics-tests tests/integration/fcitx_capture_diagnostics_tests.cpp
        src/selection-agent/fcitxwriter.cpp src/selection-agent/fcitxwriter.h)
    target_link_libraries(fcitx-capture-diagnostics-tests PRIVATE selection-core Qt6::DBus Qt6::Test)
    add_test(NAME fcitx-capture-diagnostics COMMAND ${DBUS_RUN_SESSION_PROGRAM} --
        $<TARGET_FILE:fcitx-capture-diagnostics-tests>)
    set_tests_properties(fcitx-capture-diagnostics PROPERTIES TIMEOUT 40)
    add_executable(fcitx-host-tests tests/integration/fcitx_host_tests.cpp
        src/selection-agent/fcitxwriter.cpp src/selection-agent/fcitxwriter.h)
    target_include_directories(fcitx-host-tests PRIVATE src)
    target_link_libraries(fcitx-host-tests PRIVATE selection-core Qt6::Widgets Qt6::DBus Qt6::Test)
    add_executable(feature-preferences-tests tests/unit/feature_preferences_tests.cpp)
    target_link_libraries(feature-preferences-tests PRIVATE selection-core Qt6::Test)
    add_test(NAME feature-preferences COMMAND feature-preferences-tests)
    add_executable(logging-tests tests/unit/logging_tests.cpp)
    target_link_libraries(logging-tests PRIVATE selection-ai Qt6::Test)
    add_test(NAME runtime-logging COMMAND logging-tests)
    add_executable(conversation-tests tests/unit/conversation_tests.cpp)
    target_link_libraries(conversation-tests PRIVATE selection-ai Qt6::Test)
    add_test(NAME conversation-session COMMAND conversation-tests)
    add_executable(scope-ui-tests tests/unit/scope_ui_tests.cpp)
    target_link_libraries(scope-ui-tests PRIVATE selection-ui Qt6::Test)
    add_test(NAME scope-ui COMMAND scope-ui-tests)
    set_tests_properties(scope-ui PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_executable(result-visual-tests tests/unit/result_visual_tests.cpp)
    target_link_libraries(result-visual-tests PRIVATE selection-ui Qt6::Test)
    add_test(NAME result-visual COMMAND result-visual-tests)
    set_tests_properties(result-visual PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_executable(interface-tests tests/unit/interface_tests.cpp)
    target_link_libraries(interface-tests PRIVATE selection-ui selection-ai selection-app-support Qt6::Test)
    add_test(NAME interface-localization COMMAND interface-tests)
    set_tests_properties(interface-localization PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_executable(credentials-tests tests/unit/credentials_tests.cpp src/app/credentials.cpp src/app/credentials.h)
    target_include_directories(credentials-tests PRIVATE src)
    target_link_libraries(credentials-tests PRIVATE selection-core Qt6::Test Qt6::DBus PkgConfig::SECRET)
    target_link_options(credentials-tests PRIVATE -Wl,--wrap=secret_item_create_sync -Wl,--wrap=secret_service_search_sync)
    add_test(NAME credentials-config COMMAND ${CMAKE_COMMAND} -E env --unset=SELECTION_PRIVATE_KEYRING_TEST
        $<TARGET_FILE:credentials-tests>)
    set_tests_properties(credentials-config PROPERTIES TIMEOUT 120)
    add_executable(settings-feedback-tests tests/integration/settings_feedback_tests.cpp
        src/app/controller.cpp src/app/controller.h src/app/credentials.cpp src/app/credentials.h
        src/app/startup.cpp src/app/startup.h)
    target_link_libraries(settings-feedback-tests PRIVATE selection-ui selection-app-support selection-ai Dtk6::Widget Qt6::DBus Qt6::Test PkgConfig::SECRET)
    target_compile_definitions(settings-feedback-tests PRIVATE SELECTION_TESTING)
    add_executable(scope-controller-tests tests/integration/scope_controller_tests.cpp
        src/app/controller.cpp src/app/controller.h src/app/credentials.cpp src/app/credentials.h
        src/app/startup.cpp src/app/startup.h)
    target_link_libraries(scope-controller-tests PRIVATE selection-ui selection-app-support selection-ai Dtk6::Widget Qt6::DBus Qt6::Test PkgConfig::XCB PkgConfig::SECRET)
    target_compile_definitions(scope-controller-tests PRIVATE SELECTION_TESTING)
    add_executable(core-tests tests/unit/core_tests.cpp)
    target_link_libraries(core-tests PRIVATE selection-core selection-ai Qt6::Test)
    add_test(NAME core-contracts COMMAND core-tests)
    add_executable(ipc-tests tests/integration/ipc_tests.cpp)
    target_link_libraries(ipc-tests PRIVATE selection-core Qt6::Test)
    add_test(NAME private-agent-ipc COMMAND ipc-tests $<TARGET_FILE:ai-selection-agent>)
    add_executable(provider-tests tests/integration/provider_tests.cpp)
    target_link_libraries(provider-tests PRIVATE selection-ai Qt6::Test)
    add_test(NAME local-provider COMMAND provider-tests)
    add_executable(selection-probe tests/integration/selection_probe.cpp
        src/selection-agent/primaryselection.cpp src/selection-agent/primaryselection.h)
    add_library(selection-accessibility-test STATIC src/selection-agent/accessibility.cpp src/selection-agent/accessibility.h)
    target_compile_definitions(selection-accessibility-test PUBLIC SELECTION_TEST_PROBE)
    target_link_libraries(selection-accessibility-test PUBLIC selection-core PkgConfig::ATSPI)
    add_executable(active-selection-tests tests/integration/active_selection_tests.cpp)
    target_link_libraries(active-selection-tests PRIVATE selection-accessibility-test Qt6::DBus Qt6::Test)
    target_link_libraries(selection-probe PRIVATE selection-accessibility-test Qt6::DBus PkgConfig::XCB)
    add_executable(selection-fixture tests/integration/selection_fixture.cpp)
    target_link_libraries(selection-fixture PRIVATE selection-ui Qt6::DBus)
    add_executable(desktop-guard-tests tests/integration/desktop_guard_tests.cpp)
    target_link_libraries(desktop-guard-tests PRIVATE selection-core Qt6::DBus Qt6::Test PkgConfig::XCB)
    add_executable(agent-wake-tests tests/integration/agent_wake_tests.cpp
        src/selection-agent/agent.cpp src/selection-agent/agent.h
        src/selection-agent/primaryselection.cpp src/selection-agent/primaryselection.h
        src/selection-agent/fcitxwriter.cpp src/selection-agent/fcitxwriter.h
        src/selection-agent/x11selectionsource.cpp src/selection-agent/x11selectionsource.h
        src/selection-agent/x11gesture.cpp src/selection-agent/x11gesture.h)
    target_link_libraries(agent-wake-tests PRIVATE selection-core selection-accessibility Qt6::DBus Qt6::Test PkgConfig::XCB PkgConfig::X11_HOOK)
    add_dependencies(agent-wake-tests selection-fixture)
    add_executable(x11-gesture-tests tests/integration/x11_gesture_tests.cpp
        src/selection-agent/x11gesture.cpp src/selection-agent/x11gesture.h)
    target_link_libraries(x11-gesture-tests PRIVATE selection-core Qt6::Test PkgConfig::X11_HOOK)
    add_executable(primary-selection-tests tests/integration/primary_selection_tests.cpp
        src/selection-agent/primaryselection.cpp src/selection-agent/primaryselection.h)
    target_link_libraries(primary-selection-tests PRIVATE selection-core Qt6::Test PkgConfig::XCB)
    add_executable(x11-source-tests tests/integration/x11_source_tests.cpp
        src/selection-agent/x11selectionsource.cpp src/selection-agent/x11selectionsource.h)
    target_include_directories(x11-source-tests PRIVATE src)
    target_link_libraries(x11-source-tests PRIVATE Qt6::Test PkgConfig::XCB)
    target_link_options(x11-source-tests PRIVATE
        -Wl,--wrap=xcb_get_window_attributes -Wl,--wrap=xcb_get_window_attributes_reply
        -Wl,--wrap=xcb_translate_coordinates -Wl,--wrap=xcb_translate_coordinates_reply
        -Wl,--wrap=xcb_get_geometry -Wl,--wrap=xcb_query_tree)
    if(SELECTION_ENABLE_DESKTOP_TESTS)
        find_package(Python3 REQUIRED COMPONENTS Interpreter)
        find_program(XEPHYR_PROGRAM Xephyr REQUIRED)
        find_program(DBUS_RUN_SESSION_PROGRAM dbus-run-session REQUIRED)
        add_test(NAME isolated-desktop COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_SOURCE_DIR}/tests/integration/run_desktop_checks.py --build $<TARGET_FILE_DIR:ai-selection>)
        set_tests_properties(isolated-desktop PROPERTIES TIMEOUT 210 RUN_SERIAL TRUE)
    endif()
endif()
install(TARGETS ai-selection ai-selection-agent RUNTIME DESTINATION bin)

add_subdirectory(cli)
install(TARGETS ai-selection-fcitx LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}/fcitx5)
install(FILES src/fcitx-bridge/ai-selection-bridge.conf DESTINATION share/fcitx5/addon)
install(FILES assets/icons/ai-selection.svg DESTINATION share/icons/hicolor/scalable/apps)
foreach(icon_size IN LISTS application_icon_sizes)
    install(FILES assets/icons/${icon_size}x${icon_size}/ai-selection.png
        DESTINATION share/icons/hicolor/${icon_size}x${icon_size}/apps)
endforeach()
