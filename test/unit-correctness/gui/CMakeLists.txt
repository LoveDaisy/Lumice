# FieldSchema, DefaultsPresenter and ConfigSummaryPresenter are compiled once by lumice_gui_obj.
# These consolidated tests exercise their pure interfaces without a window.
# Headless document units: no frame loop or GL context is created by these cases.
set(LUMICE_DOCUMENT_UNIT_TESTS
    "${CMAKE_CURRENT_LIST_DIR}/test_armed_mode.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/test_render_session_presenter.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/test_color_class_presenter.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/test_field_schema.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/test_defaults_presenter.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/test_project_codec.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/test_core_json_importer.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/test_engine_scene_bridge.cpp")
