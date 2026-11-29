# Included after the Viewer target is created; no edits to pinned ReShade.
# Keep the currently running first FX executable intact.
set(SNOWPASTEL_FX_STAGE_DIR "${CMAKE_BINARY_DIR}/newview-unmodified" CACHE PATH "Independent unmodified FX runtime staging")
set_target_properties(${VIEWER_BINARY_NAME} PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY "${SNOWPASTEL_FX_STAGE_DIR}"
  OUTPUT_NAME "snowpastel-unmodified-fx"
  PDB_NAME "snowpastel-unmodified-fx"
  COMPILE_PDB_NAME "snowpastel-unmodified-fx")
add_subdirectory("${SNOWPASTEL_FX_ROOT}/fx-runtime" "${CMAKE_BINARY_DIR}/shadefx")
target_sources(${VIEWER_BINARY_NAME} PRIVATE
  "${SNOWPASTEL_FX_ROOT}/viewer-fx/llsnowpastelfx.cpp"
  "${SNOWPASTEL_FX_ROOT}/viewer-fx/llsnowpastelfx.h")
set_property(SOURCE "${SNOWPASTEL_FX_ROOT}/viewer-fx/llsnowpastelfx.cpp" APPEND
  PROPERTY INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}")
target_include_directories(${VIEWER_BINARY_NAME} PRIVATE "${SNOWPASTEL_FX_ROOT}/viewer-fx")
target_link_libraries(${VIEWER_BINARY_NAME} snowpastel_fx_compiler)
file(MAKE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/app_settings/shade_fx")
configure_file("${SNOWPASTEL_FX_ROOT}/effects/SnowPastelMonochrome.fx"
  "${CMAKE_CURRENT_SOURCE_DIR}/app_settings/shade_fx/SnowPastelMonochrome.fx" COPYONLY)
add_custom_command(TARGET ${VIEWER_BINARY_NAME} POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${RESHADE_FX_SOURCE_DIR}/../LICENSE.md"
    "$<TARGET_FILE_DIR:${VIEWER_BINARY_NAME}>/ReShade-FX-LICENSE.txt")
