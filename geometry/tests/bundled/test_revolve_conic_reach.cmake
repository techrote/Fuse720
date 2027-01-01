# SPDX-License-Identifier: MIT
target_sources(test_geometry_base PRIVATE tests/test_revolve_conic_reach.cpp)
add_test(NAME geometry.revolve_conic_reach COMMAND test_geometry_base revolve_conic_reach)