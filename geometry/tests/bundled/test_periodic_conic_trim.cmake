# SPDX-License-Identifier: MIT
# Periodic imported conic trims retain analytic profile closure and extrusion.
target_sources(test_geometry_base PRIVATE tests/test_periodic_conic_trim.cpp)
add_test(NAME geometry.periodic_conic_trim COMMAND test_geometry_base periodic_conic_trim)