# snow: the snow depth gauge's logic. See iWeather/CMakeLists.txt. Added by
# iWeather/CMakeLists.txt.

# --- weather_snow (header only, no dependencies) ----------------------------------
add_library(weather_snow INTERFACE)
target_include_directories(weather_snow INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/inc)
target_compile_features(weather_snow INTERFACE cxx_std_14)

# --- host test ---------------------------------------------------------------------
if(SENSOR_FW_BUILD_TESTS)
    add_executable(range_window_test test/range_window_test.cpp)
    target_link_libraries(range_window_test PRIVATE weather_snow)
    add_test(NAME range_window_test COMMAND range_window_test)
    set_tests_properties(range_window_test PROPERTIES TIMEOUT 60)
endif()
