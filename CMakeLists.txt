cmake_minimum_required(VERSION 3.20)
project(ZoomPanAutocad VERSION 0.1.0 LANGUAGES CXX)

add_library(gesture_engine src/gesture_engine.cpp)
target_include_directories(gesture_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(gesture_engine PUBLIC cxx_std_17)

if(WIN32)
    add_executable(ZoomPanAutocad WIN32 src/main_windows.cpp)
    target_compile_definitions(ZoomPanAutocad PRIVATE _WIN32_WINNT=0x0A00 WIN32_LEAN_AND_MEAN NOMINMAX)
    target_link_libraries(ZoomPanAutocad PRIVATE gesture_engine user32)
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(gesture_engine_tests tests/gesture_engine_tests.cpp)
    target_link_libraries(gesture_engine_tests PRIVATE gesture_engine)
    add_test(NAME gesture_engine_tests COMMAND gesture_engine_tests)
endif()
