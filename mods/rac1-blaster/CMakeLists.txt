# rac1-blaster (GPL-3.0-or-later, see LICENSE): the RaC1 Blaster as a custom weapon of
# openrac-weapons, which it reaches only through its service (include/openrac-weapons/service.h).
openrac_add_mod(rac1_blaster MANIFEST openrac-mod.json SOURCES
  src/main.cpp)
target_include_directories(rac1_blaster PRIVATE ${PROJECT_SOURCE_DIR}/include)
set_target_properties(rac1_blaster PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
if(NOT MSVC)
  target_compile_options(rac1_blaster PRIVATE -Wall -Wextra)
endif()
