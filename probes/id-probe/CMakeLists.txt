# The borrowed-id probe: a read-only diagnostic mod for stage 1 (docs/01-borrowed-id-safety.md).
openrac_add_mod(orw_id_probe MANIFEST openrac-mod.json SOURCES src/probe.cpp)
target_include_directories(orw_id_probe PRIVATE ${PROJECT_SOURCE_DIR}/src)
set_target_properties(orw_id_probe PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
if(NOT MSVC)
  target_compile_options(orw_id_probe PRIVATE -Wall -Wextra)
endif()
