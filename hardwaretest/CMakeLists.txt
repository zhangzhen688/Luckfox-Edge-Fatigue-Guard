cmake_minimum_required(VERSION 3.10)
project(pc_tts_test)

set(CMAKE_CXX_STANDARD 17)

# 指定头文件路径 (项目根目录下的 include)
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/../include)

add_executable(pc_tts_test pc_tts_test.cc)
