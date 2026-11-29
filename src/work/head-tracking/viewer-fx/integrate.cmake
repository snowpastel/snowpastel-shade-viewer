# Isolated wrapper around the existing Explorer build. Keep its source and EXE.
get_filename_component(TRACK_ROOT "${SNOWPASTEL_FX_ROOT}" ABSOLUTE)
get_filename_component(TRACK_PROJECT "${TRACK_ROOT}/../.." ABSOLUTE)
set(SNOWPASTEL_FX_ROOT "${TRACK_PROJECT}/experiments/viewer-fx-explorer")
include("${SNOWPASTEL_FX_ROOT}/viewer-fx/integrate.cmake")
set(SNOWPASTEL_FX_ROOT "${TRACK_ROOT}")
get_target_property(track_sources ${VIEWER_BINARY_NAME} SOURCES)
list(REMOVE_ITEM track_sources pipeline.cpp "${CMAKE_CURRENT_SOURCE_DIR}/pipeline.cpp"
  "${TRACK_PROJECT}/experiments/viewer-fx-explorer/viewer-fx/llfloaterfxexplorer.cpp")
set_property(TARGET ${VIEWER_BINARY_NAME} PROPERTY SOURCES "${track_sources}")
foreach(name pipeline llfloaterfxexplorer llsnowpasteltracking)
  target_sources(${VIEWER_BINARY_NAME} PRIVATE "${TRACK_ROOT}/viewer-fx/${name}.cpp")
  set_property(SOURCE "${TRACK_ROOT}/viewer-fx/${name}.cpp" PROPERTY INCLUDE_DIRECTORIES
    "${CMAKE_CURRENT_SOURCE_DIR};${TRACK_ROOT}/viewer-fx;${TRACK_PROJECT}/experiments/viewer-fx-explorer/viewer-fx;${TRACK_PROJECT}/experiments/reshade-full/viewer-fx")
endforeach()
set(SNOWPASTEL_FX_STAGE_DIR "${CMAKE_BINARY_DIR}/newview-head-tracking" CACHE PATH "Head tracking trial" FORCE)
set_target_properties(${VIEWER_BINARY_NAME} PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY "${SNOWPASTEL_FX_STAGE_DIR}"
  OUTPUT_NAME "SnowPastelShadeHeadTracking" PDB_NAME "SnowPastelShadeHeadTracking")
