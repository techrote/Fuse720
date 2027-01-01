# SPDX-License-Identifier: MIT
cmake_minimum_required(VERSION 3.22)
project(Fuse720CutScopePanelWitness LANGUAGES CXX)
set(CMAKE_AUTOMOC ON)
find_package(Qt6 REQUIRED COMPONENTS Widgets Test)
enable_testing()
add_executable(fuse720_cut_scope_panel main.cpp
  ../../framework/CutTargetsPanel.cpp ../../framework/CutTargetsPanel.hpp
  ../../framework/NoticePlaces.cpp ../../framework/NoticeLevel.cpp
  ../../framework/Theme.cpp ../../framework/ChromeStyle.cpp
  ../../framework/ModelMessages.cpp ../../framework/ModelMessageTemplates.cpp
  ../../framework/Language.cpp)
target_compile_features(fuse720_cut_scope_panel PRIVATE cxx_std_17)
target_link_libraries(fuse720_cut_scope_panel PRIVATE Qt6::Widgets Qt6::Test)
if(MSVC)
  target_compile_options(fuse720_cut_scope_panel PRIVATE /utf-8 /Zc:__cplusplus)
endif()
add_test(NAME cut_scope_panel_A COMMAND fuse720_cut_scope_panel A)
add_test(NAME cut_scope_panel_B COMMAND fuse720_cut_scope_panel B)
set_tests_properties(cut_scope_panel_A cut_scope_panel_B PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 20)
