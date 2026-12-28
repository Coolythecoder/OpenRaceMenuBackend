cmake_minimum_required(VERSION 3.25)
project(ORMExample LANGUAGES CXX)

# Match the static release CRT used by the backend's CommonLibSSE-NG build.
# Override this cache setting when using a differently built CommonLib package.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>" CACHE STRING "CommonLibSSE runtime")
if(NOT TARGET CommonLibSSE::CommonLibSSE)
    find_package(directxtk CONFIG REQUIRED)
    find_package(CommonLibSSE CONFIG REQUIRED)
endif()
find_path(ORM_SDK_INCLUDE_DIR orm/ClientSKSE.h
    PATHS "${CMAKE_CURRENT_SOURCE_DIR}/../include" "${CMAKE_CURRENT_SOURCE_DIR}/../../include"
    NO_DEFAULT_PATH REQUIRED)

add_library(ORMExample SHARED Example.cpp)
target_compile_features(ORMExample PRIVATE cxx_std_23)
target_include_directories(ORMExample PRIVATE "${ORM_SDK_INCLUDE_DIR}")
target_link_libraries(ORMExample PRIVATE CommonLibSSE::CommonLibSSE)
if(MSVC)
    target_compile_options(ORMExample PRIVATE /bigobj /utf-8)
endif()
