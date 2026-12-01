cmake_minimum_required(VERSION 3.22)
project(imu_to_image_live C)

set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CUSTOMIZE_BUILD ON CACHE BOOL "" FORCE)
# PNG export is provided by the separately vendored stb_image_write header.
set(SUPPORT_IMAGE_EXPORT OFF CACHE BOOL "" FORCE)
set(SUPPORT_MODULE_RAUDIO OFF)
set(SUPPORT_MODULE_RMODELS OFF)

add_subdirectory(thirdparty/raylib)

add_executable(imu_demo_live main.c)
target_compile_features(imu_demo_live PRIVATE c_std_11)
target_compile_definitions(imu_demo_live PRIVATE IMU_TO_IMAGE_RAYLIB)
target_include_directories(imu_demo_live PRIVATE thirdparty/raylib/src)
target_link_libraries(imu_demo_live PRIVATE raylib m)
