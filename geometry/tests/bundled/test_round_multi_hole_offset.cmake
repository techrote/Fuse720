# SPDX-License-Identifier: MIT
# Multi-round vent clearance with exact native union and island refusal.
target_sources(test_geometry_base PRIVATE tests/test_round_multi_hole_offset.cpp)
add_test(NAME geometry.round_multi_hole_offset COMMAND test_geometry_base round_multi_hole_offset)
set_tests_properties(geometry.round_multi_hole_offset PROPERTIES TIMEOUT 60)
