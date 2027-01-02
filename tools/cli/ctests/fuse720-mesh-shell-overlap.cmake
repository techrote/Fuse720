# SPDX-License-Identifier: MIT
set(fuse720_mesh_shell_overlap "${CMAKE_CURRENT_BINARY_DIR}/fuse720-mesh-shell-overlap")
file(MAKE_DIRECTORY "${fuse720_mesh_shell_overlap}")
add_test(NAME cli.fuse720_mesh_shell_overlap
  COMMAND mitcad-cli run "${CMAKE_CURRENT_SOURCE_DIR}/tests/fuse720_mesh_shell_overlap.json")
set_tests_properties(cli.fuse720_mesh_shell_overlap PROPERTIES
  WORKING_DIRECTORY "${fuse720_mesh_shell_overlap}")
