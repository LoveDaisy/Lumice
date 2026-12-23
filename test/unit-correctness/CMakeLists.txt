# Header-only finite-distance physics, exercised by the native correctness target.
target_sources(unit_correctness_test PRIVATE
  "${PROJ_TEST_DIR}/unit-correctness/core/test_spectral_sampling.cpp"
  "${PROJ_TEST_DIR}/unit-correctness/core/test_lamp_path_plan.cpp"
  "${PROJ_TEST_DIR}/unit-correctness/core/test_divergent_math.cpp"
  "${PROJ_TEST_DIR}/unit-correctness/core/test_divergent_simulator.cpp"
  "${PROJ_TEST_DIR}/unit-correctness/config/test_lamp_config.cpp"
  "${PROJ_TEST_DIR}/unit-correctness/server/test_c_api_light_geometry.cpp")
