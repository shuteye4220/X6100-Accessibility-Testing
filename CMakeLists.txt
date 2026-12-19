cmake_minimum_required(VERSION 3.23)

# Require C11 standard globally
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

project(x6100_gui)

# Desktop simulator: runs the GUI in a window on an x86 Linux PC (or WSL2)
# with a stand-in for the radio's BASE board. See SIMULATOR.md.
option(X6100_SIM "Build the desktop simulator instead of the radio firmware" OFF)

include_directories(.)
include_directories(third-party/rapidxml)
include_directories(third-party/utf8)

if(ENABLE_TESTING)
        Include(FetchContent)

        FetchContent_Declare(
        Catch2
        GIT_REPOSITORY https://github.com/catchorg/Catch2.git
        GIT_TAG        v3.4.0 # or a later release
        )

        FetchContent_MakeAvailable(Catch2)

        add_compile_definitions(LV_DRAW_NEON=0)


        # include_directories(${CMAKE_CURRENT_SOURCE_DIR}/tests/mock_gpiod)
        FetchContent_Declare(
        aether_x6100_control
        GIT_REPOSITORY https://github.com/gdyuldin/X6100Control.git
        GIT_TAG        v0.16.1
        )
        FetchContent_MakeAvailable(aether_x6100_control)

elseif(X6100_SIM)
        add_compile_definitions(LV_DRAW_NEON=0 X6100_SIM=1)

        # RHVoice and ft8_lib, built by sim/deps.sh (the radio's versions).
        set(X6100_SIM_DEPS "${CMAKE_CURRENT_SOURCE_DIR}/sim/.deps" CACHE PATH
            "Prefix holding RHVoice and ft8_lib for the simulator")
        include_directories(${X6100_SIM_DEPS}/include ${X6100_SIM_DEPS}/include/RHVoice)
        link_directories(${X6100_SIM_DEPS}/lib)
        set(CMAKE_BUILD_RPATH ${X6100_SIM_DEPS}/lib)

        find_package(Threads REQUIRED)
else()
        add_compile_options(-mtune=cortex-a7 -mcpu=cortex-a7 -mfloat-abi=hard -mfpu=neon-vfpv4)
endif()

add_subdirectory(lvgl)

if(ENABLE_TESTING)
        enable_testing()
        add_subdirectory(tests)
else()
        if(X6100_SIM)
                add_subdirectory(sim)
        endif()
        add_subdirectory(src)
        add_subdirectory(lv_drivers)
        add_subdirectory(sql)
        install(TARGETS ${PROJECT_NAME} DESTINATION sbin)
        install(DIRECTORY rootfs/
                DESTINATION /
                USE_SOURCE_PERMISSIONS
        )
        install(DIRECTORY images DESTINATION share/x6100)
        # Callsign -> country for the FT8/FT4 table (AD1C, country-files.com)
        install(FILES third-party/cty/cty.dat DESTINATION share/x6100)
endif()


