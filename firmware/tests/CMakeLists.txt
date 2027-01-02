cmake_minimum_required(VERSION 3.16)
project(smart_heart_firmware_core_tests LANGUAGES CXX)

if(MSVC)
    set(SMART_HEART_WARNING_FLAGS /W4 /WX)
else()
    set(SMART_HEART_WARNING_FLAGS -Wall -Wextra -Werror)
endif()

add_executable(message_test
    message_test.cpp
    ../src/message.cpp
)

target_include_directories(message_test PRIVATE ../include)
target_compile_features(message_test PRIVATE cxx_std_11)
target_compile_options(message_test PRIVATE ${SMART_HEART_WARNING_FLAGS})

add_executable(lighting_test
    lighting_test.cpp
    ../src/lighting.cpp
)

target_include_directories(lighting_test PRIVATE ../include)
target_compile_features(lighting_test PRIVATE cxx_std_11)
target_compile_options(lighting_test PRIVATE ${SMART_HEART_WARNING_FLAGS})

add_executable(lighting_controller_test
    lighting_controller_test.cpp
    ../src/lighting.cpp
    ../src/lighting_controller.cpp
)

target_include_directories(lighting_controller_test PRIVATE ../include)
target_compile_features(lighting_controller_test PRIVATE cxx_std_11)
target_compile_options(lighting_controller_test PRIVATE ${SMART_HEART_WARNING_FLAGS})

add_executable(message_archive_test
    message_archive_test.cpp
    ../src/message.cpp
    ../src/message_archive.cpp
)

target_include_directories(message_archive_test PRIVATE ../include)
target_compile_features(message_archive_test PRIVATE cxx_std_11)
target_compile_options(message_archive_test PRIVATE ${SMART_HEART_WARNING_FLAGS})

add_executable(message_codec_test
    message_codec_test.cpp
    ../src/message.cpp
    ../src/message_codec.cpp
)

target_include_directories(message_codec_test PRIVATE ../include)
target_compile_features(message_codec_test PRIVATE cxx_std_11)
target_compile_options(message_codec_test PRIVATE ${SMART_HEART_WARNING_FLAGS})

add_executable(archive_storage_test
    archive_storage_test.cpp
)

target_include_directories(archive_storage_test PRIVATE ../include)
target_compile_features(archive_storage_test PRIVATE cxx_std_11)
target_compile_options(archive_storage_test PRIVATE ${SMART_HEART_WARNING_FLAGS})

add_executable(quick_action_queue_test
    quick_action_queue_test.cpp
    ../src/quick_action_queue.cpp
    ../src/message.cpp
)

target_include_directories(quick_action_queue_test PRIVATE ../include)
target_compile_features(quick_action_queue_test PRIVATE cxx_std_11)
target_compile_options(quick_action_queue_test PRIVATE ${SMART_HEART_WARNING_FLAGS})

add_executable(quick_action_outbox_test
    quick_action_outbox_test.cpp
    ../src/quick_action_outbox.cpp
    ../src/quick_action_queue.cpp
    ../src/message.cpp
)

target_include_directories(quick_action_outbox_test PRIVATE ../include)
target_compile_features(quick_action_outbox_test PRIVATE cxx_std_11)
target_compile_options(quick_action_outbox_test PRIVATE ${SMART_HEART_WARNING_FLAGS})

add_executable(device_connection_config_test
    device_connection_config_test.cpp
    ../src/device_connection_config.cpp
)

target_include_directories(device_connection_config_test PRIVATE ../include)
target_compile_features(device_connection_config_test PRIVATE cxx_std_11)
target_compile_options(device_connection_config_test PRIVATE ${SMART_HEART_WARNING_FLAGS})


add_executable(incoming_message_handler_test
    incoming_message_handler_test.cpp
    ../src/incoming_message_handler.cpp
    ../src/message.cpp
)

target_include_directories(incoming_message_handler_test PRIVATE ../include)
target_compile_features(incoming_message_handler_test PRIVATE cxx_std_11)
target_compile_options(incoming_message_handler_test PRIVATE ${SMART_HEART_WARNING_FLAGS})

add_executable(archive_codec_test
    archive_codec_test.cpp
    ../src/message.cpp
    ../src/message_codec.cpp
    ../src/message_archive.cpp
    ../src/archive_codec.cpp
)

target_include_directories(archive_codec_test PRIVATE ../include)
target_compile_features(archive_codec_test PRIVATE cxx_std_11)
target_compile_options(archive_codec_test PRIVATE ${SMART_HEART_WARNING_FLAGS})

add_executable(device_configuration_test
    device_configuration_test.cpp
    ../src/device_configuration.cpp
)

target_include_directories(device_configuration_test PRIVATE ../include)
target_compile_features(device_configuration_test PRIVATE cxx_std_11)
target_compile_options(device_configuration_test PRIVATE ${SMART_HEART_WARNING_FLAGS})

enable_testing()
add_test(NAME message_validation COMMAND message_test)
add_test(NAME message_codec COMMAND message_codec_test)
add_test(NAME archive_codec COMMAND archive_codec_test)
add_test(NAME archive_storage COMMAND archive_storage_test)
add_test(NAME quick_action_queue COMMAND quick_action_queue_test)
add_test(NAME quick_action_outbox COMMAND quick_action_outbox_test)
add_test(NAME device_connection_config COMMAND device_connection_config_test)
add_test(NAME incoming_message_handler COMMAND incoming_message_handler_test)
add_test(NAME message_archive COMMAND message_archive_test)
add_test(NAME lighting_engine COMMAND lighting_test)
add_test(NAME lighting_controller COMMAND lighting_controller_test)

add_executable(device_protocol_dispatcher_test
    device_protocol_dispatcher_test.cpp
    ../src/device_protocol_dispatcher.cpp
    ../src/device_configuration.cpp
    ../src/incoming_message_handler.cpp
    ../src/persistent_message_store.cpp
    ../src/message_archive.cpp
    ../src/message_codec.cpp
    ../src/archive_codec.cpp
    ../src/lighting.cpp
    ../src/lighting_controller.cpp
    ../src/quick_action_outbox.cpp
    ../src/quick_action_queue.cpp
    ../src/message.cpp
)

target_include_directories(device_protocol_dispatcher_test PRIVATE ../include)
target_compile_features(device_protocol_dispatcher_test PRIVATE cxx_std_11)
target_compile_options(device_protocol_dispatcher_test PRIVATE ${SMART_HEART_WARNING_FLAGS})
add_test(NAME device_protocol_dispatcher COMMAND device_protocol_dispatcher_test)

add_executable(persistent_message_store_test
    persistent_message_store_test.cpp
    ../src/persistent_message_store.cpp
    ../src/message.cpp
    ../src/message_archive.cpp
    ../src/message_codec.cpp
    ../src/archive_codec.cpp
)

target_include_directories(persistent_message_store_test PRIVATE ../include)
target_compile_features(persistent_message_store_test PRIVATE cxx_std_11)
target_compile_options(persistent_message_store_test PRIVATE ${SMART_HEART_WARNING_FLAGS})
add_test(NAME persistent_message_store COMMAND persistent_message_store_test)

add_test(NAME device_configuration COMMAND device_configuration_test)


add_executable(device_ui_test
    device_ui_test.cpp
    ../src/device_ui.cpp
)
target_include_directories(device_ui_test PRIVATE ../include)
target_compile_features(device_ui_test PRIVATE cxx_std_11)
target_compile_options(device_ui_test PRIVATE ${SMART_HEART_WARNING_FLAGS})
add_test(NAME device_ui_layout COMMAND device_ui_test)

add_executable(device_ui_renderer_test
    device_ui_renderer_test.cpp
    ../src/device_ui.cpp
    ../src/device_ui_renderer.cpp
)
target_include_directories(device_ui_renderer_test PRIVATE ../include)
target_compile_features(device_ui_renderer_test PRIVATE cxx_std_11)
target_compile_options(device_ui_renderer_test PRIVATE ${SMART_HEART_WARNING_FLAGS})
add_test(NAME device_ui_renderer COMMAND device_ui_renderer_test)

add_executable(ui_view_model_test
    ui_view_model_test.cpp
    ../src/ui_view_model.cpp
    ../src/message.cpp
    ../src/message_archive.cpp
)
target_include_directories(ui_view_model_test PRIVATE ../include)
target_compile_features(ui_view_model_test PRIVATE cxx_std_11)
target_compile_options(ui_view_model_test PRIVATE ${SMART_HEART_WARNING_FLAGS})
add_test(NAME ui_view_model COMMAND ui_view_model_test)

add_executable(touch_coordinate_mapper_test
    touch_coordinate_mapper_test.cpp
    ../src/device_ui.cpp
    ../src/touch_coordinate_mapper.cpp
)
target_include_directories(touch_coordinate_mapper_test PRIVATE ../include)
target_compile_features(touch_coordinate_mapper_test PRIVATE cxx_std_11)
target_compile_options(touch_coordinate_mapper_test PRIVATE ${SMART_HEART_WARNING_FLAGS})
add_test(NAME touch_coordinate_mapper COMMAND touch_coordinate_mapper_test)
add_executable(touch_calibration_wizard_test
    touch_calibration_wizard_test.cpp
    ../src/touch_calibration_wizard.cpp
    ../src/touch_coordinate_mapper.cpp
)
target_include_directories(touch_calibration_wizard_test PRIVATE ../include)
target_compile_features(touch_calibration_wizard_test PRIVATE cxx_std_11)
target_compile_options(touch_calibration_wizard_test PRIVATE ${SMART_HEART_WARNING_FLAGS})
add_test(NAME touch_calibration_wizard COMMAND touch_calibration_wizard_test)
add_executable(touch_calibration_record_codec_test
    touch_calibration_record_codec_test.cpp
    ../src/touch_calibration_record_codec.cpp
)
target_include_directories(touch_calibration_record_codec_test PRIVATE ../include)
target_compile_features(touch_calibration_record_codec_test PRIVATE cxx_std_11)
target_compile_options(touch_calibration_record_codec_test PRIVATE ${SMART_HEART_WARNING_FLAGS})
add_test(NAME touch_calibration_record_codec COMMAND touch_calibration_record_codec_test)



add_executable(touch_navigation_controller_test
    touch_navigation_controller_test.cpp
    ../src/device_ui.cpp
    ../src/touch_navigation_controller.cpp
)
target_include_directories(touch_navigation_controller_test PRIVATE ../include)
target_compile_features(touch_navigation_controller_test PRIVATE cxx_std_11)
target_compile_options(touch_navigation_controller_test PRIVATE ${SMART_HEART_WARNING_FLAGS})
add_test(NAME touch_navigation_controller COMMAND touch_navigation_controller_test)

add_executable(device_ui_session_test
    device_ui_session_test.cpp
    ../src/device_ui.cpp
    ../src/device_ui_renderer.cpp
    ../src/device_ui_session.cpp
    ../src/touch_coordinate_mapper.cpp
    ../src/touch_navigation_controller.cpp
    ../src/ui_view_model.cpp
    ../src/message.cpp
    ../src/message_archive.cpp
)
target_include_directories(device_ui_session_test PRIVATE ../include)
target_compile_features(device_ui_session_test PRIVATE cxx_std_11)
target_compile_options(device_ui_session_test PRIVATE ${SMART_HEART_WARNING_FLAGS})
add_test(NAME device_ui_session COMMAND device_ui_session_test)

add_executable(quick_action_ui_bridge_test
    quick_action_ui_bridge_test.cpp
    ../src/quick_action_ui_bridge.cpp
    ../src/device_ui.cpp
    ../src/quick_action_outbox.cpp
    ../src/quick_action_queue.cpp
    ../src/message.cpp
)
target_include_directories(quick_action_ui_bridge_test PRIVATE ../include)
target_compile_features(quick_action_ui_bridge_test PRIVATE cxx_std_11)
target_compile_options(quick_action_ui_bridge_test PRIVATE ${SMART_HEART_WARNING_FLAGS})
add_test(NAME quick_action_ui_bridge COMMAND quick_action_ui_bridge_test)

add_executable(quick_action_runtime_coordinator_test
    quick_action_runtime_coordinator_test.cpp
    ../src/quick_action_runtime_coordinator.cpp
    ../src/quick_action_ui_bridge.cpp
    ../src/device_ui.cpp
    ../src/device_ui_renderer.cpp
    ../src/device_ui_session.cpp
    ../src/touch_coordinate_mapper.cpp
    ../src/touch_navigation_controller.cpp
    ../src/ui_view_model.cpp
    ../src/message.cpp
    ../src/message_archive.cpp
    ../src/quick_action_outbox.cpp
    ../src/quick_action_queue.cpp
)
target_include_directories(quick_action_runtime_coordinator_test PRIVATE ../include)
target_compile_features(quick_action_runtime_coordinator_test PRIVATE cxx_std_11)
target_compile_options(quick_action_runtime_coordinator_test PRIVATE ${SMART_HEART_WARNING_FLAGS})
add_test(NAME quick_action_runtime_coordinator COMMAND quick_action_runtime_coordinator_test)

add_executable(connection_provisioning_test
    connection_provisioning_test.cpp
    ../src/connection_provisioning.cpp
    ../src/device_connection_config.cpp
)
target_include_directories(connection_provisioning_test PRIVATE ../include)
target_compile_features(connection_provisioning_test PRIVATE cxx_std_11)
target_compile_options(connection_provisioning_test PRIVATE ${SMART_HEART_WARNING_FLAGS})
add_test(NAME connection_provisioning COMMAND connection_provisioning_test)

add_executable(provisioning_frame_codec_test
    provisioning_frame_codec_test.cpp
    ../src/provisioning_frame_codec.cpp
    ../src/device_connection_config.cpp
)
target_include_directories(provisioning_frame_codec_test PRIVATE ../include)
target_compile_features(provisioning_frame_codec_test PRIVATE cxx_std_11)
target_compile_options(provisioning_frame_codec_test PRIVATE ${SMART_HEART_WARNING_FLAGS})
add_test(NAME provisioning_frame_codec COMMAND provisioning_frame_codec_test)

add_executable(mobile_setup_request_test
    mobile_setup_request_test.cpp
    ../src/mobile_setup_request.cpp
)
target_include_directories(mobile_setup_request_test PRIVATE ../include)
target_compile_features(mobile_setup_request_test PRIVATE cxx_std_11)
target_compile_options(mobile_setup_request_test PRIVATE ${SMART_HEART_WARNING_FLAGS})
add_test(NAME mobile_setup_request COMMAND mobile_setup_request_test)

add_executable(device_claim_provisioning_flow_test
    device_claim_provisioning_flow_test.cpp
    ../src/device_claim_provisioning_flow.cpp
    ../src/connection_provisioning.cpp
    ../src/mobile_setup_request.cpp
    ../src/device_connection_config.cpp
)
target_include_directories(device_claim_provisioning_flow_test PRIVATE ../include)
target_compile_features(device_claim_provisioning_flow_test PRIVATE cxx_std_11)
target_compile_options(device_claim_provisioning_flow_test PRIVATE ${SMART_HEART_WARNING_FLAGS})
add_test(NAME device_claim_provisioning_flow COMMAND device_claim_provisioning_flow_test)

add_executable(mobile_setup_form_test
    mobile_setup_form_test.cpp
    ../src/mobile_setup_form.cpp
    ../src/mobile_setup_request.cpp
)
target_include_directories(mobile_setup_form_test PRIVATE ../include)
target_compile_features(mobile_setup_form_test PRIVATE cxx_std_11)
target_compile_options(mobile_setup_form_test PRIVATE ${SMART_HEART_WARNING_FLAGS})
add_test(NAME mobile_setup_form COMMAND mobile_setup_form_test)
