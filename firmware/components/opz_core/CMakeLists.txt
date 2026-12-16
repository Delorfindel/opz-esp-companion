# Glue: compiles the portable core/ sources in place (no copies).
# No CONFIGURE_DEPENDS (not allowed in the requirements pass): run `idf.py reconfigure` after adding files.
get_filename_component(OPZ_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
file(GLOB_RECURSE OPZ_CORE_SRCS "${OPZ_ROOT}/core/src/*.cpp")
idf_component_register(SRCS ${OPZ_CORE_SRCS}
                       INCLUDE_DIRS "${OPZ_ROOT}/core/include"
                       PRIV_INCLUDE_DIRS "${OPZ_ROOT}/core/src")
# Portable code is warning-clean on host; IDF upgrades some GCC 14 warnings to errors, keep them as warnings.
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-error=format-truncation)
