# SPDX-License-Identifier: MIT
# Press-fit features use only the active polygon/rib dimensions.
target_sources(test_geometry_booleans PRIVATE tests/test_press_fit_active_size.cpp)
add_test(NAME geometry.press_fit_active_size COMMAND test_geometry_booleans press_fit_active_size)
set_tests_properties(geometry.press_fit_active_size PROPERTIES TIMEOUT 120)
