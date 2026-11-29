# FX controls extend the verified unmodified-FX runtime, keeping old EXEs intact.
set(SNOWPASTEL_FX_STAGE_DIR "${CMAKE_BINARY_DIR}/newview-fx-ui" CACHE PATH "FX controls runtime staging" FORCE)
set_target_properties(${VIEWER_BINARY_NAME} PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY "${SNOWPASTEL_FX_STAGE_DIR}"
  OUTPUT_NAME "snowpastel-fx-ui"
  PDB_NAME "snowpastel-fx-ui"
  COMPILE_PDB_NAME "snowpastel-unmodified-fx")
get_filename_component(SNOWPASTEL_FX_BASE_ROOT "${SNOWPASTEL_FX_ROOT}/../fx-unmodified" ABSOLUTE)
add_subdirectory("${SNOWPASTEL_FX_BASE_ROOT}/fx-runtime" "${CMAKE_BINARY_DIR}/shadefx")
foreach(name llsnowpastelfx llfloatersnowpastelfx)
  target_sources(${VIEWER_BINARY_NAME} PRIVATE
    "${SNOWPASTEL_FX_ROOT}/viewer-fx/${name}.cpp"
    "${SNOWPASTEL_FX_ROOT}/viewer-fx/${name}.h")
  set_property(SOURCE "${SNOWPASTEL_FX_ROOT}/viewer-fx/${name}.cpp" APPEND
    PROPERTY INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR};${SNOWPASTEL_FX_ROOT}/viewer-fx")
endforeach()
# Keep the existing public runtime header (byte-identical) and target flags;
# only the new floater and registry need the controls header directory.
target_include_directories(${VIEWER_BINARY_NAME} PRIVATE "${SNOWPASTEL_FX_BASE_ROOT}/viewer-fx")
set_property(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/llviewerfloaterreg.cpp" APPEND
  PROPERTY INCLUDE_DIRECTORIES "${SNOWPASTEL_FX_ROOT}/viewer-fx")
target_link_libraries(${VIEWER_BINARY_NAME} snowpastel_fx_compiler)
foreach(language en ja)
  configure_file("${SNOWPASTEL_FX_ROOT}/ui/${language}/floater_snowpastel_fx.xml"
    "${CMAKE_CURRENT_SOURCE_DIR}/skins/default/xui/${language}/floater_snowpastel_fx.xml" COPYONLY)
endforeach()
file(MAKE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/app_settings/shade_fx")
configure_file("${SNOWPASTEL_FX_ROOT}/effects/SnowPastelMonochrome.fx"
  "${CMAKE_CURRENT_SOURCE_DIR}/app_settings/shade_fx/SnowPastelReShadeMonochrome.fx" COPYONLY)
# Preserve the earlier runtime's default sample in the shared build source.
configure_file("${SNOWPASTEL_FX_BASE_ROOT}/effects/SnowPastelMonochrome.fx"
  "${CMAKE_CURRENT_SOURCE_DIR}/app_settings/shade_fx/SnowPastelMonochrome.fx" COPYONLY)
configure_file("${SNOWPASTEL_FX_ROOT}/../../effects/third_party/sweetfx/upstream/Sepia.fx"
  "${CMAKE_CURRENT_SOURCE_DIR}/app_settings/shade_fx/Sepia.fx" COPYONLY)
configure_file("${SNOWPASTEL_FX_ROOT}/../../effects/third_party/sweetfx/LICENSE"
  "${CMAKE_CURRENT_SOURCE_DIR}/app_settings/shade_fx/SweetFX-LICENSE.txt" COPYONLY)
add_custom_command(TARGET ${VIEWER_BINARY_NAME} POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${RESHADE_FX_SOURCE_DIR}/../LICENSE.md"
    "$<TARGET_FILE_DIR:${VIEWER_BINARY_NAME}>/ReShade-FX-LICENSE.txt"
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/app_settings/shade_fx"
    "$<TARGET_FILE_DIR:${VIEWER_BINARY_NAME}>/app_settings/shade_fx")
