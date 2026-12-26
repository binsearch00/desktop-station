# The following lines of boilerplate have to be in your project's
# CMakeLists in this exact order for cmake to work correctly
cmake_minimum_required(VERSION 3.5)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)

set(EXTRA_COMPONENT_DIRS  ../../components)

set(EXCLUDE_COMPONENTS LoRaWAN)

add_compile_options(-fdiagnostics-color=always -w)

project(indicator_basis)

# 只替换本应用中 LVGL 的分配器，不改 ESP-IDF 的全局 malloc 策略或上游源码。
if(CONFIG_SPIRAM AND CONFIG_LV_MEM_CUSTOM)
    idf_component_get_property(lvgl_lib lvgl COMPONENT_LIB)
    target_include_directories(${lvgl_lib} PRIVATE "${CMAKE_CURRENT_LIST_DIR}/main/memory")
    target_compile_definitions(${lvgl_lib} PRIVATE
        LV_MEM_CUSTOM_INCLUDE="station_lv_memory.h"
        LV_MEM_CUSTOM_ALLOC=station_lv_malloc
        LV_MEM_CUSTOM_REALLOC=station_lv_realloc
        LV_MEM_CUSTOM_FREE=heap_caps_free)
endif()

foreach(setting CONFIG_STATION_HOST_LINK_MAC CONFIG_STATION_HOST_LINK_ALT_MAC)
    if("${${setting}}" STREQUAL "02:00:00:00:00:00")
        message(FATAL_ERROR "${setting} is the macOS placeholder MAC. Use the actual network interface address.")
    endif()
endforeach()
