# Keep the previous build settings and cached objects; output this experiment separately.
get_filename_component(SNOWPASTEL_FULL_ROOT "${SNOWPASTEL_FX_ROOT}" ABSOLUTE)
set(SNOWPASTEL_FX_ROOT "${SNOWPASTEL_FULL_ROOT}/../fx-controls")
include("${SNOWPASTEL_FX_ROOT}/viewer-fx/integrate.cmake")
set(SNOWPASTEL_FX_ROOT "${SNOWPASTEL_FULL_ROOT}")
set(SNOWPASTEL_FX_STAGE_DIR "${CMAKE_BINARY_DIR}/newview-reshade-full" CACHE PATH "Full ReShade experiment staging" FORCE)
set_target_properties(${VIEWER_BINARY_NAME} PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY "${SNOWPASTEL_FX_STAGE_DIR}"
  OUTPUT_NAME "snowpastel-reshade-full"
  PDB_NAME "snowpastel-reshade-full")
get_target_property(full_sources ${VIEWER_BINARY_NAME} SOURCES)
list(FILTER full_sources EXCLUDE REGEX "fx-controls/viewer-fx/llfloatersnowpastelfx\\.(cpp|h)$")
set_property(TARGET ${VIEWER_BINARY_NAME} PROPERTY SOURCES "${full_sources}")
foreach(name llsnowpastelfull llfloatersnowpastelfx)
  target_sources(${VIEWER_BINARY_NAME} PRIVATE "${SNOWPASTEL_FULL_ROOT}/viewer-fx/${name}.cpp")
  set_property(SOURCE "${SNOWPASTEL_FULL_ROOT}/viewer-fx/${name}.cpp" PROPERTY
    INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR};${SNOWPASTEL_FULL_ROOT}/viewer-fx")
endforeach()
foreach(name pipeline llviewerdisplay llviewerwindow llviewerfloaterreg)
  set_property(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/${name}.cpp" PROPERTY
    INCLUDE_DIRECTORIES "${SNOWPASTEL_FULL_ROOT}/viewer-fx")
endforeach()
