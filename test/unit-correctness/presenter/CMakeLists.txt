# Pure Presenter contracts run in the native unit target, including BUILD_GUI=OFF.
target_sources(unit_correctness_test PRIVATE
  "${CMAKE_CURRENT_LIST_DIR}/test_derived_query_node.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/test_armed_mode.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/test_render_session_presenter.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/test_color_class_presenter.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/test_field_schema.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/test_defaults_presenter.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/test_project_codec.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/test_core_json_importer.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/test_engine_scene_bridge.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/test_lamp_scene.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/test_lamp_distance_profile.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/test_presenter_analysis_list.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/test_analyze_band_map.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/test_analyze_session.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/test_analyze_viewmodel.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/test_inspector_presentation.cpp"
)
