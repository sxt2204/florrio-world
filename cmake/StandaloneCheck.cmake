# Fails when the source tree (outside documentation) refers to the sibling
# checkouts. Documentation is allowed to cite them as audit references; build
# inputs and code are not.
if(NOT DEFINED SOURCE_ROOT)
  message(FATAL_ERROR "StandaloneCheck requires -DSOURCE_ROOT")
endif()

# Provenance comments may name a source repository; only path-like references
# would make the build depend on a checkout.
string(CONCAT sibling_parent "../" "florrio-")
string(CONCAT wave_repo "florrio-" "wave/")
string(CONCAT legacy_repo "florrio-" "legacy/")
set(forbidden "${sibling_parent}" "${wave_repo}" "${legacy_repo}")
set(scan_directories server cmake data tools tests web)
set(scan_files CMakeLists.txt package.json)

set(violations "")
foreach(directory IN LISTS scan_directories)
  if(NOT IS_DIRECTORY "${SOURCE_ROOT}/${directory}")
    continue()
  endif()
  file(
    GLOB_RECURSE files
    RELATIVE "${SOURCE_ROOT}"
    "${SOURCE_ROOT}/${directory}/*"
  )
  list(FILTER files EXCLUDE REGEX "^${directory}/local/")
  foreach(relative IN LISTS files)
    if(IS_DIRECTORY "${SOURCE_ROOT}/${relative}")
      continue()
    endif()
    if(relative STREQUAL "cmake/StandaloneCheck.cmake")
      continue()
    endif()
    file(READ "${SOURCE_ROOT}/${relative}" content LIMIT 1048576)
    foreach(token IN LISTS forbidden)
      string(FIND "${content}" "${token}" position)
      if(NOT position EQUAL -1)
        list(APPEND violations "${relative}: ${token}")
      endif()
    endforeach()
  endforeach()
endforeach()

foreach(relative IN LISTS scan_files)
  if(NOT EXISTS "${SOURCE_ROOT}/${relative}")
    continue()
  endif()
  file(READ "${SOURCE_ROOT}/${relative}" content)
  foreach(token IN LISTS forbidden)
    string(FIND "${content}" "${token}" position)
    if(NOT position EQUAL -1)
      list(APPEND violations "${relative}: ${token}")
    endif()
  endforeach()
endforeach()

if(violations)
  string(REPLACE ";" "\n  " rendered "${violations}")
  message(FATAL_ERROR "Sibling repository references found:\n  ${rendered}")
endif()
message(STATUS "Standalone check passed: no sibling repository references")
