# OpenRAC custom weapon framework: standalone prototype for Ratchet & Clank: Going Commando.
#
#   python3 tools/fetch_sdk.py          # the SDK sdk.lock pins, into .sdk/
#   cmake -S . -B build -G Ninja
#   cmake --build build
#   python3 .sdk/openrac-mod-sdk-*/tools/package_mod.py build/package/<mod> -o dist
cmake_minimum_required(VERSION 3.20)
project(openrac_custom_weapons_prototype LANGUAGES C CXX)

if(MSVC)
  add_compile_options(/utf-8)
endif()

# The SDK: the release sdk.lock pins (tools/fetch_sdk.py puts it in .sdk/); OPENRAC_SDK=<dir> (an
# unpacked SDK, or sdk/ in a checkout of OpenRAC) or OpenRACMod_DIR=<dir>/cmake for another.
if(NOT OpenRACMod_DIR)
  if(DEFINED OPENRAC_SDK)
    set(OpenRACMod_DIR "${OPENRAC_SDK}/cmake")
  else()
    file(READ "${CMAKE_CURRENT_SOURCE_DIR}/sdk.lock" lock)
    string(JSON sdk_version GET "${lock}" version)
    set(OpenRACMod_DIR "${CMAKE_CURRENT_SOURCE_DIR}/.sdk/openrac-mod-sdk-${sdk_version}/cmake")
    if(NOT EXISTS "${OpenRACMod_DIR}/OpenRACModConfig.cmake")
      message(FATAL_ERROR "No OpenRAC mod SDK ${sdk_version}: run python3 tools/fetch_sdk.py first "
                          "(or pass -DOPENRAC_SDK=<an unpacked SDK>)")
    endif()
  endif()
endif()
find_package(OpenRACMod 1.42 REQUIRED)

# Stage 1: the read-only borrowed-id probe.
add_subdirectory(probes/id-probe)

# Phase 2: the engine-free core (registry), a static library any mod in this repo links.
add_library(orw_core STATIC src/core/registry.cpp)
target_include_directories(orw_core PUBLIC ${PROJECT_SOURCE_DIR}/src)
set_target_properties(orw_core PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON POSITION_INDEPENDENT_CODE ON)
if(NOT MSVC)
  target_compile_options(orw_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Phase 3: the RaC2 proxy backend's logic, engine-free (the game is reached through Engine).
add_library(orw_rac2 STATIC src/backend/rac2/proxy_backend.cpp)
target_link_libraries(orw_rac2 PUBLIC orw_core)
set_target_properties(orw_rac2 PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON POSITION_INDEPENDENT_CODE ON)
if(NOT MSVC)
  target_compile_options(orw_rac2 PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Phase 3: the prototype mod.
add_subdirectory(mods/openrac-weapons)

# Phase 4c: the RaC1 Blaster (GPL-3.0-or-later), a separate mod on the framework's service.
add_subdirectory(mods/rac1-blaster)

# RACRL's Blaster (GPL-3.0-or-later) ported onto the service. Windows only (Win32 file calls).
if(WIN32)
  add_subdirectory(mods/racrl-blaster)
endif()

include(CTest)
if(BUILD_TESTING)
  add_executable(orw_registry_test tests/registry_test.cpp)
  target_link_libraries(orw_registry_test PRIVATE orw_core)
  set_target_properties(orw_registry_test PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
  add_test(NAME orw_registry COMMAND orw_registry_test)
  add_executable(orw_proxy_backend_test tests/proxy_backend_test.cpp)
  target_link_libraries(orw_proxy_backend_test PRIVATE orw_rac2)
  set_target_properties(orw_proxy_backend_test PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
  add_test(NAME orw_proxy_backend COMMAND orw_proxy_backend_test)
endif()
