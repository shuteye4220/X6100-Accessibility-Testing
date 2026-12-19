# X6100 desktop simulator (see SIMULATOR.md).
#
# Builds:
#   aether_x6100_control - the real library's high-level control.c on top
#                          of a stand-in for the BASE board (mock/)
#   x6100_sim            - SDL window, display planes and input devices

include(FetchContent)
include(GenerateExportHeader)

# The same control library version the radio's buildroot ships.
FetchContent_Declare(
    x6100_control_src
    GIT_REPOSITORY https://github.com/OpenX6100/X6100Control.git
    GIT_TAG        v0.16.3
    GIT_SHALLOW    TRUE
)
FetchContent_GetProperties(x6100_control_src)
if(NOT x6100_control_src_POPULATED)
    FetchContent_Populate(x6100_control_src)
endif()

add_library(aether_x6100_control STATIC
    mock/control_wrap.c
    mock/base_mock.c
)
generate_export_header(aether_x6100_control
    BASE_NAME AETHER_X6100CTRL
    EXPORT_MACRO_NAME AETHER_X6100CTRL_API
    EXPORT_FILE_NAME ${CMAKE_CURRENT_BINARY_DIR}/include/aether_radio/x6100_control/api.h
)
target_compile_definitions(aether_x6100_control PUBLIC AETHER_X6100CTRL_STATIC_DEFINE)
target_include_directories(aether_x6100_control
    PUBLIC
        ${x6100_control_src_SOURCE_DIR}/include
        ${CMAKE_CURRENT_BINARY_DIR}/include
    PRIVATE
        ${x6100_control_src_SOURCE_DIR}/src
)
# ft8_lib (sim/.deps): the simulated FT8 stations' messages.
target_link_libraries(aether_x6100_control PRIVATE m Threads::Threads ft8)

find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)
pkg_check_modules(PULSE_SIMPLE REQUIRED IMPORTED_TARGET libpulse-simple)

add_library(x6100_sim STATIC sim_platform.c sim_audio.c)
target_include_directories(x6100_sim PRIVATE mock)
target_link_libraries(x6100_sim PUBLIC PkgConfig::SDL2 PkgConfig::PULSE_SIMPLE lvgl aether_x6100_control Threads::Threads)

# The radio's LVGL branch (gdyuldin/lvgl, neon_draw) only builds its
# software blending with ARM NEON: the plain C fallback of
# map_normal_mask_8() has a missing brace and a mask array passed where
# one value is expected. Compile a copy with that one function fixed,
# leaving the submodule itself untouched.
set(_blend_src ${CMAKE_SOURCE_DIR}/lvgl/src/draw/sw/lv_draw_sw_blend.c)
set(_blend_out ${CMAKE_CURRENT_BINARY_DIR}/lvgl_fix/lv_draw_sw_blend.c)
set(_blend_fn_start "static inline void map_normal_mask_8(lv_color_t *dest_buf, const lv_color_t *src_buf, const lv_opa_t *mask, lv_opa_t opa) {\n    // Unroll")
set(_blend_fn_fixed "static inline void map_normal_mask_8(lv_color_t *dest_buf, const lv_color_t *src_buf, const lv_opa_t *mask, lv_opa_t opa) {
    /* x6100-sim: fixed plain C fallback (sim/CMakeLists.txt) */
    for (uint8_t i = 0; i < 8; ++i) {
        lv_opa_t m = mask[i] >= LV_OPA_MAX ? opa : (lv_opa_t)((opa * mask[i]) >> 8);
        map_mask_1(&dest_buf[i], &src_buf[i], m);
    }
}
")

file(READ ${_blend_src} _blend)
string(FIND "${_blend}" "${_blend_fn_start}" _a)
if(_a EQUAL -1)
    # The branch changed: build it as it is (it may be fixed upstream).
    message(STATUS "x6100-sim: LVGL blend fallback looks different, building it unchanged")
else()
    string(SUBSTRING "${_blend}" 0 ${_a} _head)
    string(SUBSTRING "${_blend}" ${_a} -1 _rest)
    string(FIND "${_rest}" "\n#endif" _b)
    string(SUBSTRING "${_rest}" ${_b} -1 _tail)
    file(WRITE ${_blend_out}.new "${_head}${_blend_fn_fixed}${_tail}")
    configure_file(${_blend_out}.new ${_blend_out} COPYONLY)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${_blend_src})

    get_target_property(_lvgl_srcs lvgl SOURCES)
    list(REMOVE_ITEM _lvgl_srcs ${_blend_src})
    list(APPEND _lvgl_srcs ${_blend_out})
    set_property(TARGET lvgl PROPERTY SOURCES ${_lvgl_srcs})
    set_source_files_properties(${_blend_out} TARGET_DIRECTORY lvgl
        PROPERTIES INCLUDE_DIRECTORIES ${CMAKE_SOURCE_DIR}/lvgl/src/draw/sw)
endif()
