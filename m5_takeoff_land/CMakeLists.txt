cmake_minimum_required(VERSION 3.5)
project(m5_takeoff_land C)

# ---------------------------------------------------------------------------
# 指向妙算 3 上固定版本的 PSDK 3.16.0
# 如果目录改名, 只需改这一行
# ---------------------------------------------------------------------------
set(PSDK_ROOT "/open_app/DC_M4D_Dev/Payload-SDK" CACHE PATH "PSDK 3.16.0 根目录")

if (NOT EXISTS "${PSDK_ROOT}/psdk_lib/lib/aarch64-linux-gnu-gcc/libpayloadsdk.a")
    message(FATAL_ERROR "找不到 libpayloadsdk.a, 请检查 PSDK_ROOT=${PSDK_ROOT}")
endif ()

set(SAMPLE_C     "${PSDK_ROOT}/samples/sample_c")
set(LINUX_COMMON "${SAMPLE_C}/platform/linux/common")
set(MANIFOLD3    "${SAMPLE_C}/platform/linux/manifold3")

# 与官方 manifold3 CMakeLists 保持一致的编译选项
set(CMAKE_C_FLAGS "-pthread -std=gnu99")
set(CMAKE_EXE_LINKER_FLAGS "-pthread")
add_definitions(-D_GNU_SOURCE)
add_definitions(-DSYSTEM_ARCH_LINUX)
add_definitions(-DPLATFORM_ARCH_aarch64=1)

# ---------------------------------------------------------------------------
# 源文件: 只取需要的, 不 glob 整个 module_sample
# ---------------------------------------------------------------------------
file(GLOB OSAL_SRC "${LINUX_COMMON}/osal/*.c")
file(GLOB HAL_SRC  "${MANIFOLD3}/hal/*.c")

include_directories("${PSDK_ROOT}/psdk_lib/include")
include_directories("${SAMPLE_C}/module_sample")
include_directories("${LINUX_COMMON}")
include_directories("${LINUX_COMMON}/osal")
include_directories("${MANIFOLD3}/hal")
# 凭证头文件复用官方 sample 中已安装的那一份, 不再复制第二处
include_directories("${MANIFOLD3}/application")

if (NOT EXECUTABLE_OUTPUT_PATH)
    set(EXECUTABLE_OUTPUT_PATH ${CMAKE_BINARY_DIR}/bin)
endif ()

add_executable(${PROJECT_NAME}
        main.c
        ${OSAL_SRC}
        ${HAL_SRC})

target_link_libraries(${PROJECT_NAME}
        "${PSDK_ROOT}/psdk_lib/lib/aarch64-linux-gnu-gcc/libpayloadsdk.a"
        m dl pthread)
