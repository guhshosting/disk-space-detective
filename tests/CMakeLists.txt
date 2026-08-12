# SPDX-License-Identifier: MIT
#
# Test suite for disk-space-detective. Two kinds of tests:
#
#   1. Unit tests (tests/unit/): link directly against the dsd_core static
#      library and exercise individual modules (byte formatting, mount
#      table parsing, the scanner, the recommendation engine, formatters,
#      CLI argument parsing) against temporary fixture directories. These
#      never touch the developer's real filesystem.
#
#   2. Integration tests (tests/integration/): shell scripts that invoke
#      the actual compiled `disk-space-detective` binary and check its
#      output/exit codes end-to-end.
#
# No external test framework (GoogleTest/Catch2) is used, consistent with
# the project's zero-unnecessary-dependency policy; see
# tests/unit/test_framework.h for the tiny self-rolled framework.

add_executable(dsd_unit_tests
  unit/test_main.cpp
  unit/fixture_utils.cpp
  unit/test_byte_format.cpp
  unit/test_mount_table.cpp
  unit/test_path_utils.cpp
  unit/test_filesystem_info.cpp
  unit/test_scanner.cpp
  unit/test_recommendation_engine.cpp
  unit/test_formatter_json.cpp
  unit/test_formatter_markdown.cpp
  unit/test_formatter_text.cpp
  unit/test_args.cpp
)
target_link_libraries(dsd_unit_tests PRIVATE dsd_core)
target_include_directories(dsd_unit_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/unit)

add_test(NAME unit_tests COMMAND dsd_unit_tests)

# --- Integration tests -------------------------------------------------
# Each script receives the path to the compiled binary as $1 and exits
# non-zero on failure. Scripts internally skip (exit 0 with a "SKIP:"
# message) rather than fail when a required Linux feature (e.g.
# unprivileged mount namespaces) is unavailable in the current
# environment.
set(DSD_BINARY $<TARGET_FILE:disk-space-detective>)

file(GLOB DSD_INTEGRATION_SCRIPTS "${CMAKE_CURRENT_SOURCE_DIR}/integration/*.sh")
foreach(script ${DSD_INTEGRATION_SCRIPTS})
  get_filename_component(script_name ${script} NAME_WE)
  add_test(NAME integration_${script_name}
           COMMAND bash ${script} ${DSD_BINARY})
endforeach()
