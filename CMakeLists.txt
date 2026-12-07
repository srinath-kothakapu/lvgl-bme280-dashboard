cmake_minimum_required(VERSION 3.16)
project(lvgl_bme280_dashboard C)

set(CMAKE_C_STANDARD 11)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Debug)
endif()

include(FetchContent)

# --- FreeRTOS kernel, POSIX port (tasks run as Linux threads) ---------------
FetchContent_Declare(freertos_kernel
  GIT_REPOSITORY https://github.com/FreeRTOS/FreeRTOS-Kernel.git
  GIT_TAG        V11.2.0
  GIT_SHALLOW    TRUE)
add_library(freertos_config INTERFACE)
target_include_directories(freertos_config SYSTEM INTERFACE ${CMAKE_SOURCE_DIR}/config)
set(FREERTOS_HEAP "4" CACHE STRING "" FORCE)
set(FREERTOS_PORT "GCC_POSIX" CACHE STRING "" FORCE)
FetchContent_MakeAvailable(freertos_kernel)

# --- LVGL --------------------------------------------------------------------
find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL2 REQUIRED sdl2)

set(LV_BUILD_CONF_DIR ${CMAKE_SOURCE_DIR}/config CACHE PATH "" FORCE)
set(LV_CONF_BUILD_DISABLE_EXAMPLES ON CACHE BOOL "" FORCE)
set(LV_CONF_BUILD_DISABLE_DEMOS ON CACHE BOOL "" FORCE)
set(LV_CONF_BUILD_DISABLE_THORVG_INTERNAL ON CACHE BOOL "" FORCE)
FetchContent_Declare(lvgl
  GIT_REPOSITORY https://github.com/lvgl/lvgl.git
  GIT_TAG        v9.3.0
  GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(lvgl)
target_include_directories(lvgl PUBLIC ${SDL2_INCLUDE_DIRS})
target_link_libraries(lvgl PUBLIC ${SDL2_LINK_LIBRARIES})

# --- Unity, for the C unit tests --------------------------------------------
FetchContent_Declare(unity
  GIT_REPOSITORY https://github.com/ThrowTheSwitch/Unity.git
  GIT_TAG        v2.6.1
  GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(unity)
target_compile_definitions(unity PUBLIC UNITY_INCLUDE_DOUBLE)

# --- coverage (gcov) ---------------------------------------------------------
# Set after the dependencies on purpose, so only my own code is instrumented,
# not LVGL, FreeRTOS or Unity.
option(ENABLE_COVERAGE "Build with gcov flags for a coverage report" OFF)
if(ENABLE_COVERAGE)
  add_compile_options(--coverage -O0)
  add_link_options(--coverage)
endif()

# --- sensor driver, no OS, no LVGL (this part goes onto the MCU unchanged) ---
add_library(bme280 STATIC src/sensor/bme280.c src/sensor/bme280_sim.c)
target_include_directories(bme280 PUBLIC src/sensor)
target_compile_options(bme280 PRIVATE -Wall -Wextra -Werror -Wconversion -Wno-sign-conversion)

# --- the app, built twice: with a window and without ------------------------
set(APP_SOURCES
  src/main.c
  src/settings.c
  src/board_sim.c
  src/tasks/sensor_task.c
  src/tasks/ui_task.c
  src/tasks/logger_task.c
  src/ui/ui.c)

foreach(variant sdl headless)
  if(variant STREQUAL "sdl")
    set(exe dashboard)
  else()
    set(exe dashboard_headless)
  endif()
  add_executable(${exe} ${APP_SOURCES} src/port/display_${variant}.c)
  target_include_directories(${exe} PRIVATE src src/port)
  target_link_libraries(${exe} PRIVATE bme280 lvgl freertos_kernel m)
  target_compile_options(${exe} PRIVATE -Wall -Wextra)
  if(variant STREQUAL "headless")
    target_compile_definitions(${exe} PRIVATE DASHBOARD_HEADLESS)
  endif()
endforeach()

# --- tests --------------------------------------------------------------------
enable_testing()
add_executable(test_bme280 tests/test_bme280.c)
target_link_libraries(test_bme280 PRIVATE bme280 unity m)
target_compile_options(test_bme280 PRIVATE -Wall -Wextra -Werror)
add_test(NAME bme280_driver COMMAND test_bme280)

find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
  add_test(NAME app_run_headless
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/check_app.py $<TARGET_FILE:dashboard_headless>)
endif()
