cmake_minimum_required(VERSION 3.20)
project(opz_companion LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(OPZ_SANITIZE "Build with ASan+UBSan" OFF)
option(OPZ_BUILD_SDL "Build the interactive SDL2 simulator window" ON)

if(OPZ_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all)
  add_link_options(-fsanitize=address,undefined)
endif()
add_compile_options(-Wall -Wextra -Wno-unused-parameter)

# Portable protocol + state engine (also compiled by firmware/components/opz_core).
file(GLOB_RECURSE OPZ_CORE_SRC CONFIGURE_DEPENDS core/src/*.cpp)
add_library(opz_core STATIC ${OPZ_CORE_SRC})
target_include_directories(opz_core PUBLIC core/include PRIVATE core/src)

# Portable UI (also compiled by firmware/components/opz_ui).
file(GLOB_RECURSE OPZ_UI_SRC CONFIGURE_DEPENDS ui/src/*.cpp)
add_library(opz_ui STATIC ${OPZ_UI_SRC})
target_include_directories(opz_ui PUBLIC ui/include PRIVATE ui/src)
target_link_libraries(opz_ui PUBLIC opz_core)

# In-process virtual OP-Z (host only).
file(GLOB_RECURSE OPZ_VIRTUAL_SRC CONFIGURE_DEPENDS sim/virtual/*.cpp)
add_library(opz_virtual STATIC ${OPZ_VIRTUAL_SRC})
target_include_directories(opz_virtual PUBLIC sim/virtual/include PRIVATE sim/virtual)
target_link_libraries(opz_virtual PUBLIC opz_core)
target_compile_definitions(opz_virtual PUBLIC OPZ_FIXTURES_DIR="${CMAKE_SOURCE_DIR}/tests/fixtures")

# Desktop platform: PNG writer, headless screenshot tool, SDL simulator.
add_subdirectory(platform/desktop)

# Tests (doctest): one executable per area so workstreams build independently.
enable_testing()
foreach(area core ui integration visual)
  file(GLOB_RECURSE _src CONFIGURE_DEPENDS tests/${area}/*.cpp)
  if(_src)
    add_executable(opz_${area}_tests tests/doctest_main.cpp ${_src})
    target_include_directories(opz_${area}_tests PRIVATE third_party/doctest tests core/src ui/src)
    target_link_libraries(opz_${area}_tests PRIVATE opz_desktop_common)
    target_compile_definitions(opz_${area}_tests PRIVATE OPZ_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
    add_test(NAME ${area} COMMAND opz_${area}_tests WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
  endif()
endforeach()

# Compile the C6 rasterizer separately so the normal visual goldens still
# cover the reference renderer and the native panel path also runs on host.
add_executable(opz_c6_ui_tests tests/doctest_main.cpp tests/c6/test_panel.cpp
               platform/desktop/common/sample_states.cpp ${OPZ_UI_SRC})
target_compile_definitions(opz_c6_ui_tests PRIVATE OPZ_SOFT_FLOAT_RENDERER=1)
target_include_directories(opz_c6_ui_tests PRIVATE third_party/doctest ui/include ui/src platform/desktop/common)
target_link_libraries(opz_c6_ui_tests PRIVATE opz_core)
add_test(NAME c6_ui COMMAND opz_c6_ui_tests)
