add_executable(test_url_resolver test_url_resolver.cpp)
target_link_libraries(test_url_resolver PRIVATE estagibrowser_core)
add_test(NAME test_url_resolver COMMAND test_url_resolver)

add_executable(test_json_ipc_protocol test_json_ipc_protocol.cpp)
target_link_libraries(test_json_ipc_protocol PRIVATE estagibrowser_core)
add_test(NAME test_json_ipc_protocol COMMAND test_json_ipc_protocol)

add_executable(test_storage_manager test_storage_manager.cpp)
target_link_libraries(test_storage_manager PRIVATE estagibrowser_core)
add_test(NAME test_storage_manager COMMAND test_storage_manager)

add_executable(test_tab_memory_governor test_tab_memory_governor.cpp)
target_link_libraries(test_tab_memory_governor PRIVATE estagibrowser_core)
add_test(NAME test_tab_memory_governor COMMAND test_tab_memory_governor)

add_executable(test_content_blocker test_content_blocker.cpp)
target_link_libraries(test_content_blocker PRIVATE estagibrowser_core)
add_test(NAME test_content_blocker COMMAND test_content_blocker)

add_executable(test_shortcut_controller test_shortcut_controller.cpp)
target_link_libraries(test_shortcut_controller PRIVATE estagibrowser_core)
add_test(NAME test_shortcut_controller COMMAND test_shortcut_controller)

add_executable(test_ipc_e2e_supervisor test_ipc_e2e_supervisor.cpp)
target_link_libraries(test_ipc_e2e_supervisor PRIVATE estagibrowser_core)
target_compile_definitions(test_ipc_e2e_supervisor PRIVATE
    ENGINE_MOCK_PATH="$<TARGET_FILE:estagibrowser_engine_mock>"
)
add_dependencies(test_ipc_e2e_supervisor estagibrowser_engine_mock)
add_test(NAME test_ipc_e2e_supervisor COMMAND test_ipc_e2e_supervisor)

add_executable(test_chromium_ipc_bridge
    test_chromium_ipc_bridge.cpp
    "${CMAKE_SOURCE_DIR}/engine/chromium_qnx/src/content/shell/browser/qnx_ipc_bridge.cc"
)
target_include_directories(test_chromium_ipc_bridge PRIVATE
    "${CMAKE_SOURCE_DIR}/engine/chromium_qnx/src"
)
target_link_libraries(test_chromium_ipc_bridge PRIVATE estagibrowser_core)
target_compile_definitions(test_chromium_ipc_bridge PRIVATE
    INTEGRATION_SCRIPT_PATH="${CMAKE_SOURCE_DIR}/engine/chromium_qnx/apply_estagibrowser_integration.py"
)
add_test(NAME test_chromium_ipc_bridge COMMAND test_chromium_ipc_bridge)

find_package(Python3 COMPONENTS Interpreter REQUIRED)
add_test(NAME test_qml_static_validator
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/scripts/validate-qml.py" "${CMAKE_SOURCE_DIR}"
)
