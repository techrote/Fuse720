# SPDX-License-Identifier: MIT
# Sketch clearance through the two circular-hole near/touch/merge transition.
target_sources(test_geometry_base PRIVATE tests/test_round_hole_offset.cpp)
add_test(NAME geometry.round_hole_offset COMMAND test_geometry_base round_hole_offset)
set_tests_properties(geometry.round_hole_offset PROPERTIES TIMEOUT 60)
