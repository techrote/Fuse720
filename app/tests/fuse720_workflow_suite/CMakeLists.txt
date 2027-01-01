# SPDX-License-Identifier: MIT
cmake_minimum_required(VERSION 3.22)
project(Fuse720WorkflowSuite LANGUAGES CXX)

# Small, native, offscreen standalone workflow witnesses. These targets use
# real Qt and selected production TUs, not the integrated application's model.
# Keep this independent of the expensive application/OCCT/Rust build.
include(CTest)
if(BUILD_TESTING)
  foreach(witness IN ITEMS
      fuse720_command_routes
      fuse720_cut_scope
      fuse720_dependency_report
      fuse720_measure_history_filter
      fuse720_move_component_dialog
      fuse720_move_target_search
      fuse720_profile_store
      fuse720_runnable_search
      fuse720_selection_presets)
    add_subdirectory("${CMAKE_CURRENT_LIST_DIR}/../${witness}"
                     "${CMAKE_CURRENT_BINARY_DIR}/${witness}")
  endforeach()
endif()
