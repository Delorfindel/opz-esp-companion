# Desktop platform: shared helpers (PNG writer, scenario runner glue), headless screenshot tool and
# the interactive SDL2 simulator. Same core + UI + virtual OP-Z as everything else.
file(GLOB OPZ_DESKTOP_COMMON_SRC CONFIGURE_DEPENDS common/*.cpp)
add_library(opz_desktop_common STATIC ${OPZ_DESKTOP_COMMON_SRC})
target_include_directories(opz_desktop_common PUBLIC common)
target_link_libraries(opz_desktop_common PUBLIC opz_core opz_ui opz_virtual)

add_executable(opz_shots shots/main.cpp)
target_link_libraries(opz_shots PRIVATE opz_desktop_common)

add_executable(opz_tour tour/main.cpp)
target_link_libraries(opz_tour PRIVATE opz_desktop_common)

if(OPZ_BUILD_SDL)
  find_package(SDL2 CONFIG QUIET)
  if(SDL2_FOUND)
    add_executable(opz_sim sim/main.cpp)
    target_link_libraries(opz_sim PRIVATE opz_desktop_common SDL2::SDL2)
    if(APPLE)
      find_library(COREMIDI_FRAMEWORK CoreMIDI REQUIRED)
      find_library(COREFOUNDATION_FRAMEWORK CoreFoundation REQUIRED)
      target_sources(opz_sim PRIVATE sim/usb_midi.cpp)
      target_link_libraries(opz_sim PRIVATE ${COREMIDI_FRAMEWORK} ${COREFOUNDATION_FRAMEWORK})
      set_source_files_properties(sim/usb_midi.cpp PROPERTIES COMPILE_OPTIONS -Wno-deprecated-declarations)
    endif()
  else()
    message(WARNING "SDL2 not found: opz_sim (interactive window) not built. brew install sdl2")
  endif()
endif()
