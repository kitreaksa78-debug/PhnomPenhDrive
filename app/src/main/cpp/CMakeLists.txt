cmake_minimum_required(VERSION 3.18.1)
project(ppdrive LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(GLUE_DIR "${ANDROID_NDK}/sources/android/native_app_glue")
add_library(native_app_glue STATIC "${GLUE_DIR}/android_native_app_glue.c")
target_include_directories(native_app_glue PUBLIC "${GLUE_DIR}")

add_library(ppdrive SHARED
    core_map.cpp
    core_game.cpp
    mesh_system.cpp
    mesh_vehicles.cpp
    mesh_character.cpp
    mesh_landmarks.cpp
    mesh_environment.cpp
    render_gl.cpp
    main.cpp
)

target_include_directories(ppdrive PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${GLUE_DIR}")
set_target_properties(ppdrive PROPERTIES LINK_FLAGS "-u ANativeActivity_onCreate")

find_library(log-lib log)
find_library(android-lib android)
find_library(gles3-lib GLESv3)
find_library(egl-lib EGL)

target_link_libraries(ppdrive
    native_app_glue
    ${android-lib}
    ${log-lib}
    ${gles3-lib}
    ${egl-lib}
    z
    m
)
