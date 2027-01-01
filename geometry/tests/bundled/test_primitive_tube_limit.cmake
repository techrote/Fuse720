# SPDX-License-Identifier: MIT
# Primitive Tube: the Boolean bore's false-collapse boundary and exact
# annular-prism recovery above OCCT confusion. The normal Boolean path,
# analytic face roles and below-tolerance refusal remain unchanged.
target_sources(test_geometry_booleans PRIVATE tests/test_primitive_tube_limit.cpp)
add_test(NAME geometry.primitive_tube_limit COMMAND test_geometry_booleans primitive_tube_limit)
set_tests_properties(geometry.primitive_tube_limit PROPERTIES TIMEOUT 120)
