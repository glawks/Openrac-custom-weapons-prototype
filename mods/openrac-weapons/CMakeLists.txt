# The prototype mod (Phase 3): the core registry plus the RaC2 proxy backend.
openrac_add_mod(orw_weapons MANIFEST openrac-mod.json SOURCES
  src/main.cpp)
target_include_directories(orw_weapons PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_SOURCE_DIR}/include ${PROJECT_SOURCE_DIR}/third_party)
target_link_libraries(orw_weapons PRIVATE orw_rac2)
set_target_properties(orw_weapons PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
if(NOT MSVC)
  target_compile_options(orw_weapons PRIVATE -Wall -Wextra)
endif()
# 0.39.0: the mod's assets (the test weapons' pictures) go in the package beside the manifest.
add_custom_command(TARGET orw_weapons POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/assets ${CMAKE_BINARY_DIR}/package/orw_weapons/assets)
