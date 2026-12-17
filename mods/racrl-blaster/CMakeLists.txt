# racrl-blaster (GPL-3.0-or-later, see LICENSE and notices/): RACRL's Blaster Dev 0.5.5, ported
# to openrac-weapons' service (include/openrac-weapons/service.h). CHANGES.md lists every change.
# Windows only: its asset loader reads the prepared RaC1 data with Win32 file calls.
openrac_add_mod(racrl_blaster MANIFEST openrac-mod.json SOURCES
  src/blaster_mod.c)
target_include_directories(racrl_blaster PRIVATE ${PROJECT_SOURCE_DIR}/include)
if(MSVC)
  # RACRL declares sprintf itself (no stdio.h); the UCRT keeps the linkable one here.
  target_link_libraries(racrl_blaster PRIVATE legacy_stdio_definitions)
  # Its C is written for clang: keep MSVC's level-1 warnings only.
  target_compile_options(racrl_blaster PRIVATE /W1)
endif()
get_target_property(racrl_package racrl_blaster OPENRAC_MOD_PACKAGE_DIR)
# The falloff billboard and the third-party notices go in the archive beside the manifest.
add_custom_command(TARGET racrl_blaster POST_BUILD
  COMMAND "${CMAKE_COMMAND}" -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/local" "${racrl_package}/local"
  COMMAND "${CMAKE_COMMAND}" -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/notices" "${racrl_package}/notices"
  COMMAND "${CMAKE_COMMAND}" -E copy "${CMAKE_CURRENT_SOURCE_DIR}/CHANGES.md" "${racrl_package}/CHANGES.md"
  VERBATIM)
