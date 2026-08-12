set(DSD_CORE_SOURCES
  types.cpp
  filesystem/byte_format.cpp
  filesystem/mount_table.cpp
  filesystem/filesystem_info.cpp
  filesystem/path_utils.cpp
  scanner/scanner.cpp
  scanner/deleted_open_files.cpp
  analysis/category_detector.cpp
  analysis/analyzer.cpp
  recommendations/recommendation_engine.cpp
  output/color.cpp
  output/text_formatter.cpp
  output/json_formatter.cpp
  output/markdown_formatter.cpp
  output/formatter.cpp
  cli/args.cpp
  cli/cli_app.cpp
)

add_library(dsd_core STATIC ${DSD_CORE_SOURCES})
target_include_directories(dsd_core
  PUBLIC ${PROJECT_SOURCE_DIR}/include
  PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/output
)
target_compile_features(dsd_core PUBLIC cxx_std_17)

add_executable(disk-space-detective main.cpp)
target_link_libraries(disk-space-detective PRIVATE dsd_core)

install(TARGETS disk-space-detective
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
