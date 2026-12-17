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
# The packager takes only the manifest, the library and README*/LICENSE* files: the falloff
# billboard is written out by the mod itself (src/local_files.h) and RACRL's notices travel in
# LICENSE-THIRD-PARTY.txt.
