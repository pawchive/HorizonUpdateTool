cmake_minimum_required(VERSION 3.13)

# Configure with the libounce toolchain (see build.sh):
#   cmake -B build -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/libounce/cmake/Switch2.cmake
project(HorizonUpdateTool C CXX ASM)

if (NOT NINTENDO_SWITCH2)
    message(FATAL_ERROR "Horizon Update Tool targets Switch 2. Configure with $DEVKITPRO/libounce/cmake/Switch2.cmake (or run ./build.sh).")
endif ()

set(APP_TITLE   "Horizon Update Tool")
set(APP_AUTHOR  "thea")
set(APP_VERSION "1.0.0")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if (NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif ()

# ---------------------------------------------------------------- borealis
# Native Switch backend: nanovg on deko3d, which libounce provides for the
# Switch 2 GPU as drako3d (see third_party/borealis/library/CMakeLists.txt).
set(PLATFORM_SWITCH ON)
set(BOREALIS_USE_DEKO3D ON)
set(BRLS_UNITY_BUILD OFF)
# nanovg's deko3d backend uses glm (header-only, from devkitPro's switch-glm).
include_directories(SYSTEM "${DEVKITPRO}/portlibs/switch/include")
add_subdirectory(third_party/borealis/library EXCLUDE_FROM_ALL)

# -------------------------------------------------------------- shaders
# nanovg's deko3d shaders, compiled for the Switch 2 GPU (SM 8.6) with uam2.
find_program(UAM2_EXE NAMES uam2 HINTS "$ENV{DEVKITPRO}/tools/bin" "${DEVKITPRO}/tools/bin" REQUIRED)
set(ROMFS_DIR "${CMAKE_BINARY_DIR}/romfs")
set(SHADER_SRC "${CMAKE_SOURCE_DIR}/third_party/borealis/library/lib/extern/nanovg/deko3d/shaders")
set(SHADERS)
foreach (shader fill_vsh:vert fill_fsh:frag fill_aa_fsh:frag)
    string(REPLACE ":" ";" parts ${shader})
    list(GET parts 0 name)
    list(GET parts 1 stage)
    add_custom_command(
        OUTPUT "${ROMFS_DIR}/shaders/${name}.dksh"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${ROMFS_DIR}/shaders"
        COMMAND ${UAM2_EXE} -s ${stage} -o "${ROMFS_DIR}/shaders/${name}.dksh" "${SHADER_SRC}/${name}.glsl"
        DEPENDS "${SHADER_SRC}/${name}.glsl"
        COMMENT "uam2 ${name}.glsl")
    list(APPEND SHADERS "${ROMFS_DIR}/shaders/${name}.dksh")
endforeach ()

# --------------------------------------------------------------- the app
file(GLOB_RECURSE APP_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_SOURCE_DIR}/source/*.cpp"
    "${CMAKE_SOURCE_DIR}/source/*.c")

# source/app_init.c replaces borealis's switch_wrapper.c (see that file).
add_executable(${PROJECT_NAME} ${APP_SOURCES})
target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_SOURCE_DIR}/source
    ${CMAKE_SOURCE_DIR}/source/share/vendor)
target_compile_definitions(${PROJECT_NAME} PRIVATE
    APP_VERSION="${APP_VERSION}"
    APP_TITLE="${APP_TITLE}")
target_compile_options(${PROJECT_NAME} PRIVATE
    -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers
    -ffunction-sections -fdata-sections)
# The local-share coordinator routes a few service lookups through kaiHEN and
# corrects the SDK's packing of NS command 2010 (see source/share/vendor).
target_link_options(${PROJECT_NAME} PRIVATE
    -Wl,--gc-sections
    -Wl,--wrap=smGetServiceWrapper
    -Wl,--wrap=nsRequestReceiveApplication)
target_link_libraries(${PROJECT_NAME} PRIVATE borealis kaihen z)
set_target_properties(${PROJECT_NAME} PROPERTIES OUTPUT_NAME "${PROJECT_NAME}" SUFFIX ".elf")

# ------------------------------------------------------------------ .nro
set(NRO "${CMAKE_BINARY_DIR}/${PROJECT_NAME}.nro")
set(NACP "${CMAKE_BINARY_DIR}/${PROJECT_NAME}.nacp")
set(ICON "${CMAKE_SOURCE_DIR}/assets/icon.jpg")
file(GLOB_RECURSE ROMFS_INPUTS CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/resources/*")
add_custom_command(
    OUTPUT "${NRO}"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/resources" "${ROMFS_DIR}"
    COMMAND ${NX_NACPTOOL_EXE} --create "${APP_TITLE}" "${APP_AUTHOR}" "${APP_VERSION}" "${NACP}"
    COMMAND ${NX_ELF2NRO_EXE} "$<TARGET_FILE:${PROJECT_NAME}>" "${NRO}"
            --icon=${ICON} --nacp=${NACP} --romfsdir=${ROMFS_DIR}
    DEPENDS ${PROJECT_NAME} ${SHADERS} ${ROMFS_INPUTS} ${ICON}
    COMMENT "Packaging ${PROJECT_NAME}.nro")
add_custom_target(nro ALL DEPENDS "${NRO}")
