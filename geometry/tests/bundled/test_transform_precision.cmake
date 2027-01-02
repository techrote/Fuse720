# SPDX-License-Identifier: MIT
# Small explicit affine scale/shear must preserve geometry and not borrow rigid measures.
target_sources(test_geometry_base PRIVATE tests/test_transform_precision.cpp)
add_test(NAME geometry.transform_precision COMMAND test_geometry_base transform_precision)
