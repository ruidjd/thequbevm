cmake_minimum_required(VERSION 3.18)
project(winvm C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -O2 -Wall -Wno-unused-function -Wno-unused-parameter -fPIC")

file(GLOB CORE_SRCS "${CMAKE_CURRENT_SOURCE_DIR}/core/*.c")
file(GLOB DEV_SRCS  "${CMAKE_CURRENT_SOURCE_DIR}/devices/*.c")
file(GLOB HOST_SRCS "${CMAKE_CURRENT_SOURCE_DIR}/host/*.c")

add_library(winvm SHARED
    ${CORE_SRCS}
    ${DEV_SRCS}
    ${HOST_SRCS}
    "${CMAKE_CURRENT_SOURCE_DIR}/android/winvm_jni.c"
)

target_include_directories(winvm PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/core"
    "${CMAKE_CURRENT_SOURCE_DIR}/devices"
    "${CMAKE_CURRENT_SOURCE_DIR}/host"
)

find_library(LOG_LIB log)
find_library(ANDROID_LIB android)

target_link_libraries(winvm
    ${LOG_LIB}
    ${ANDROID_LIB}
    pthread
    m
)
