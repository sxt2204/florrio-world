include(FetchContent)
file(READ "${CMAKE_CURRENT_LIST_DIR}/dependencies.lock.json" WORLD_DEPENDENCIES)
foreach(field url sha256 expectedBoostVersion)
  string(
    JSON
    WORLD_BOOST_${field}
    GET
    "${WORLD_DEPENDENCIES}"
    dependencies
    boost
    ${field}
  )
endforeach()
set(WORLD_BOOST_ARCHIVE
    ""
    CACHE FILEPATH "Offline copy of the locked official Boost archive"
)
if(WORLD_BOOST_ARCHIVE)
  file(SHA256 "${WORLD_BOOST_ARCHIVE}" archive_hash)
  if(NOT archive_hash STREQUAL WORLD_BOOST_sha256)
    message(FATAL_ERROR "Boost archive SHA256 differs from dependencies.lock.json")
  endif()
  set(WORLD_BOOST_url "${WORLD_BOOST_ARCHIVE}")
endif()
if(POLICY CMP0135)
  cmake_policy(SET CMP0135 NEW)
endif()
fetchcontent_declare(
  world_boost
  URL "${WORLD_BOOST_url}"
  URL_HASH "SHA256=${WORLD_BOOST_sha256}"
  TLS_VERIFY TRUE
  TIMEOUT 300
  INACTIVITY_TIMEOUT 30 SOURCE_SUBDIR _world_headers_only
)
fetchcontent_makeavailable(world_boost)
file(STRINGS "${world_boost_SOURCE_DIR}/boost/version.hpp" version_line
     REGEX "^#define BOOST_VERSION "
)
if(NOT version_line STREQUAL "#define BOOST_VERSION ${WORLD_BOOST_expectedBoostVersion}")
  message(FATAL_ERROR "Locked Boost version mismatch")
endif()
add_library(world_boost_headers INTERFACE)
target_include_directories(world_boost_headers SYSTEM INTERFACE "${world_boost_SOURCE_DIR}")
target_compile_definitions(world_boost_headers INTERFACE BOOST_ERROR_CODE_HEADER_ONLY=1)
