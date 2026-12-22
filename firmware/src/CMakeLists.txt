set(WEBSOCKETS_SRC_DIR "${CMAKE_CURRENT_LIST_DIR}/../.pio/libdeps/esp32dev-idf/WebSockets/src")

idf_component_register(
    SRCS
        "archive_codec.cpp"
        "device_configuration.cpp"
        "device_connection_config.cpp"
        "device_protocol_dispatcher.cpp"
        "device_ui.cpp"
        "device_ui_renderer.cpp"
        "device_ui_session.cpp"
        "esp32_preferences_configuration_storage.cpp"
        "esp32_preferences_outbox_storage.cpp"
        "esp32_quick_action_metadata_provider.cpp"
        "esp32_websocket_transport.cpp"
        "incoming_message_handler.cpp"
        "lighting.cpp"
        "lighting_controller.cpp"
        "littlefs_archive_storage.cpp"
        "main.cpp"
        "${WEBSOCKETS_SRC_DIR}/WebSockets.cpp"
        "${WEBSOCKETS_SRC_DIR}/WebSocketsClient.cpp"
        "message.cpp"
        "message_archive.cpp"
        "message_codec.cpp"
        "persistent_message_store.cpp"
        "quick_action_outbox.cpp"
        "quick_action_queue.cpp"
        "quick_action_runtime_coordinator.cpp"
        "quick_action_ui_bridge.cpp"
        "touch_coordinate_mapper.cpp"
        "touch_navigation_controller.cpp"
        "ui_view_model.cpp"
    INCLUDE_DIRS
        "../include"
        "${WEBSOCKETS_SRC_DIR}"
    REQUIRES
        framework-arduinoespressif32
)


