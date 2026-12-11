# Include headers and build recipes so edits outside translation units also change the embedded
# source identity.
file(
  GLOB_RECURSE WORLD_BUILD_SOURCES CONFIGURE_DEPENDS
  LIST_DIRECTORIES FALSE
  RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}/server/*.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/server/*.hpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/server/*.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/server/*.inc"
  "${CMAKE_CURRENT_SOURCE_DIR}/server/*.inl"
  "${CMAKE_CURRENT_SOURCE_DIR}/cmake/*.cmake"
  "${CMAKE_CURRENT_SOURCE_DIR}/cmake/*.in"
  "${CMAKE_CURRENT_SOURCE_DIR}/cmake/*.json"
)
list(APPEND WORLD_BUILD_SOURCES CMakeLists.txt)
list(SORT WORLD_BUILD_SOURCES)

file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/build_sources.cmake" CONTENT
     "set(WORLD_BUILD_SOURCES [==[@WORLD_BUILD_SOURCES@]==])\n" @ONLY
)
set(WORLD_BUILD_INFO_SOURCE "${CMAKE_CURRENT_BINARY_DIR}/generated/$<CONFIG>/build_info.cpp")

# Check on every build, including builds without a configure step. The generator preserves the
# output and its timestamp when the identity has not changed.
add_custom_target(
  world_build_identity
  COMMAND
    "${CMAKE_COMMAND}" "-DSOURCE_ROOT=${CMAKE_CURRENT_SOURCE_DIR}"
    "-DOUTPUT=${WORLD_BUILD_INFO_SOURCE}"
    "-DINPUT_LIST=${CMAKE_CURRENT_BINARY_DIR}/generated/build_sources.cmake"
    "-DBUILD_CACHE=${CMAKE_CURRENT_BINARY_DIR}/CMakeCache.txt" "-DBUILD_TYPE=$<CONFIG>"
    "-DCOMPILER=${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}" -P
    "${CMAKE_CURRENT_LIST_DIR}/GenerateBuildIdentity.cmake"
  BYPRODUCTS "${WORLD_BUILD_INFO_SOURCE}"
  COMMENT "Checking server build time and source SHA256 identities"
  VERBATIM
)
