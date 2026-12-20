# gamma_turret_p4x_fw のホスト側ユニットテスト（ESP-IDF と LVGL を知らない部分だけ）
#   cmake -S test -B build && cmake --build build && ctest --test-dir build --output-on-failure
cmake_minimum_required(VERSION 3.16)
project(gamma_turret_p4x_fw_test CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

include(FetchContent)
FetchContent_Declare(
  googletest
  URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.zip
)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

set(FW_DIR ${CMAKE_CURRENT_SOURCE_DIR}/..)

add_executable(gamma_turret_p4x_fw_test
  ${FW_DIR}/src/demo_home.cpp
  ${FW_DIR}/src/home_imu.cpp
  ${FW_DIR}/src/robot_raster.cpp
  ${FW_DIR}/src/robot_view.cpp
  ${FW_DIR}/src/settings.cpp
  ${FW_DIR}/src/ui_flow.cpp
  test_demo_home.cpp
  test_home_data.cpp
  test_home_imu.cpp
  test_robot.cpp
  test_robot_raster.cpp
  test_robot_view.cpp
  test_settings.cpp
  test_ui_flow.cpp
)
target_include_directories(gamma_turret_p4x_fw_test PRIVATE
  ${FW_DIR}/src
  ${FW_DIR}/components/rabcl/include
)
target_link_libraries(gamma_turret_p4x_fw_test PRIVATE GTest::gtest_main)

enable_testing()
include(GoogleTest)
gtest_discover_tests(gamma_turret_p4x_fw_test)
