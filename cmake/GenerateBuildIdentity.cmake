foreach(required SOURCE_ROOT OUTPUT INPUT_LIST BUILD_CACHE BUILD_TYPE COMPILER)
  if(NOT DEFINED ${required})
    message(FATAL_ERROR "GenerateBuildIdentity requires -D${required}")
  endif()
endforeach()

include("${INPUT_LIST}")
find_package(Git QUIET)

set(WORLD_SERVER_REVISION "unversioned")
set(WORLD_REVISION_SOURCE "export")
set(WORLD_SERVER_DIRTY "false")
if(GIT_FOUND)
  execute_process(
    COMMAND "${GIT_EXECUTABLE}" -C "${SOURCE_ROOT}" rev-parse --short=12 HEAD
    OUTPUT_VARIABLE revision
    OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE revision_result
    ERROR_QUIET
  )
  if(revision_result EQUAL 0 AND revision)
    set(WORLD_SERVER_REVISION "${revision}")
    set(WORLD_REVISION_SOURCE "git")
    execute_process(
      COMMAND "${GIT_EXECUTABLE}" -C "${SOURCE_ROOT}" status --porcelain --untracked-files=no
      OUTPUT_VARIABLE git_status
      RESULT_VARIABLE git_status_result
      ERROR_QUIET
    )
    if(git_status_result EQUAL 0 AND NOT git_status STREQUAL "")
      set(WORLD_SERVER_DIRTY "true")
    endif()
  endif()
endif()

set(WORLD_BUILD_TYPE "${BUILD_TYPE}")
if(WORLD_BUILD_TYPE STREQUAL "")
  set(WORLD_BUILD_TYPE "unknown")
endif()
set(WORLD_COMPILER "${COMPILER}")
set(WORLD_SOURCE_SHA256 "")
foreach(relative IN LISTS WORLD_BUILD_SOURCES)
  file(SHA256 "${SOURCE_ROOT}/${relative}" digest)
  string(REPLACE "\\" "\\\\" escaped "${relative}")
  string(REPLACE "\"" "\\\"" escaped "${escaped}")
  string(APPEND WORLD_SOURCE_SHA256 "    {\"${escaped}\", \"${digest}\"},\n")
endforeach()

file(SHA256 "${BUILD_CACHE}" build_config_sha256)
string(
  SHA256
    identity
    "${WORLD_SERVER_REVISION}\n${WORLD_SERVER_DIRTY}\n${WORLD_REVISION_SOURCE}\n${WORLD_BUILD_TYPE}\n${WORLD_COMPILER}\n${WORLD_SOURCE_SHA256}\n${build_config_sha256}\n$ENV{SOURCE_DATE_EPOCH}"
)
if(EXISTS "${OUTPUT}" AND EXISTS "${OUTPUT}.identity")
  file(READ "${OUTPUT}.identity" previous_identity)
  if(previous_identity STREQUAL identity)
    return()
  endif()
endif()

string(TIMESTAMP WORLD_BUILD_TIME "%Y-%m-%dT%H:%M:%SZ" UTC)
configure_file("${CMAKE_CURRENT_LIST_DIR}/build_info.cpp.in" "${OUTPUT}" @ONLY)
file(WRITE "${OUTPUT}.identity" "${identity}")
