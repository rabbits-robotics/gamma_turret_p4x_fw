cmake_minimum_required(VERSION 3.16.0)
# M5Stack のライブラリ（M5IOE1、M5PM1）は、rabcl_m5 の中にある
list(APPEND EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/components/rabcl_m5/third_party")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(gamma_turret_p4x_fw)
