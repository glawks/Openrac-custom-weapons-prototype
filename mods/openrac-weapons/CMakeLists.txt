# The prototype mod (Phase 3): the core registry plus the RaC2 proxy backend.
openrac_add_mod(orw_weapons MANIFEST openrac-mod.json SOURCES
  src/main.cpp)
target_include_directories(orw_weapons PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_SOURCE_DIR}/include)
target_link_libraries(orw_weapons PRIVATE orw_rac2)
set_target_properties(orw_weapons PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
if(NOT MSVC)
  target_compile_options(orw_weapons PRIVATE -Wall -Wextra)
endif()
