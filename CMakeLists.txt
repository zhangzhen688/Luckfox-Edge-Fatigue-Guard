cmake_minimum_required(VERSION 3.10)

set(SDK_PATH $ENV{LUCKFOX_SDK_PATH})
if(NOT SDK_PATH)
    message(WARNING "Please Set Luckfox-pico SDK Path. Such as:export LUCKFOX_SDK_PATH=/home/user/luckfox-pico")
    return()
endif()

set(CMAKE_C_COMPILER "${SDK_PATH}/tools/linux/toolchain/arm-rockchip830-linux-uclibcgnueabihf/bin/arm-rockchip830-linux-uclibcgnueabihf-gcc"
)
set(CMAKE_CXX_COMPILER "${SDK_PATH}/tools/linux/toolchain/arm-rockchip830-linux-uclibcgnueabihf/bin/arm-rockchip830-linux-uclibcgnueabihf-g++"
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

project(RKV1.0)
link_directories(${CMAKE_CURRENT_SOURCE_DIR}/lib)
link_directories(${CMAKE_CURRENT_SOURCE_DIR}/lib/libdatachannel6)
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/3rdparty/ 3rdparty.out)

add_definitions(-DRV1106_1103)

set(OpenCV_DIR "${CMAKE_CURRENT_SOURCE_DIR}/lib/cmake/opencv4")
find_package(OpenCV REQUIRED)

set(THREADS_PREFER_PTHREAD_FLAG ON)
find_package(Threads REQUIRED)
set(EXAMPLE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/usr")
set(utils "${EXAMPLE_DIR}/utils")
set(SRC_DIR "${EXAMPLE_DIR}/src")


file(GLOB UTILS_FILE "${utils}/*.cc")                                                                                                        
file(GLOB SRC_FILES "${SRC_DIR}/*.cc")

list(REMOVE_ITEM SRC_FILES "${SRC_DIR}/hardware_execute.cc")

add_executable(${PROJECT_NAME} ${SRC_FILES} ${UTILS_FILE})

# 添加 hardware_execute 独立程序
add_executable(hardware_execute ${EXAMPLE_DIR}/src/hardware_execute.cc)
target_link_libraries(hardware_execute
    pthread
)
target_include_directories(hardware_execute PRIVATE 
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)


add_compile_options(-Wall -Os 
                    -DISP_HW_V30 -DRKPLATFORM=ON -DARCH64=OFF
                    -DROCKIVA -DUAPI2  -march=armv7-a      # 根据目标CPU替换
                      -mfpu=neon    -mfloat-abi=hard       # 硬浮点 ABI          # 如果有浮点单元，确认FPU类型
                    -D_LARGEFILE_SOURCE -D_LARGEFILE64_SOURCE -D_FILE_OFFSET_BITS=64 
                    )

set(CMAKE_EXE_LINKER_FLAGS  "${CMAKE_EXE_LINKER_FLAGS} -Wl,-rpath-link,${CMAKE_CURRENT_SOURCE_DIR}/lib:/usr/lib")



target_link_libraries(${PROJECT_NAME}  
                                        ${OpenCV_LIBS}
                                        ${LIBRKNNRT}
                                        ${LIBJRPT}
                                        Threads::Threads
                                        rockiva
                                        sample_comm
                                        rockit
                                        rockchip_mpp
                                        rkaiq
                                        pthread
                                        rtsp
                                        srtp2
                                        datachannel 
                                                                                                  
                                        )
                    
  target_include_directories(${PROJECT_NAME} PRIVATE         
                                                ${LIBJRPT_INCLUDES}               
                                                ${OpenCV_INCLUDE_DIRS}
                                                ${EXAMPLE_DIR}/include
                                                ${CMAKE_CURRENT_SOURCE_DIR}
                                                ${CMAKE_CURRENT_SOURCE_DIR}/usr/utils
                                                ${CMAKE_CURRENT_SOURCE_DIR}/3rdparty/rknpu2/include
                                                ${CMAKE_CURRENT_SOURCE_DIR}/common 
                                                ${CMAKE_CURRENT_SOURCE_DIR}/common/isp3.x   
                                                ${CMAKE_CURRENT_SOURCE_DIR}/include
                                                ${CMAKE_CURRENT_SOURCE_DIR}/include/rknn
                                                ${CMAKE_CURRENT_SOURCE_DIR}/include/rkaiq
                                                ${CMAKE_CURRENT_SOURCE_DIR}/include/rkaiq/uAPI2
                                                ${CMAKE_CURRENT_SOURCE_DIR}/include/rkaiq/common
                                                ${CMAKE_CURRENT_SOURCE_DIR}/include/rkaiq/xcore
                                                ${CMAKE_CURRENT_SOURCE_DIR}/include/rkaiq/algos
                                                ${CMAKE_CURRENT_SOURCE_DIR}/include/rkaiq/iq_parser
                                                ${CMAKE_CURRENT_SOURCE_DIR}/include/rkaiq/iq_parser_v2
                                                ${CMAKE_CURRENT_SOURCE_DIR}/include/rkaiq/smartIr
                                    
                                              )
                                              
