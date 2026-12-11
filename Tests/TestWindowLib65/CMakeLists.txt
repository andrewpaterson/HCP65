# Linux build of TestWindowLib65 (BaseLib + TestLib + StandardLib + CppCompilerLib + CppCompiler65Lib +
# MicroprocessorLib + AssemblerLib + Assembler65Lib + TestWindowLib65).  BaseLib, StandardLib, SupportLib,
# InputLib, WindowLib, WinRefLib, TestLib and the TestWindowLib tests (read from their .vcxproj files) are compiled
# with the 65C64 generator together with Libc65 and each test is run on the 65C64 (CFast65C64), or for the W65C816.
# TestProject65.cpp, which runs them, is shared with TestBaseLib65.
#
# Builds 32-bit (-m32, needs g++-multilib) by default.  Add -DBASELIB_64=ON
# for a 64-bit build, in its own build directory:
#
#   cmake -S HCP65/Tests/TestWindowLib65 -B build/TestWindowLib65_64 -DBASELIB_64=ON
#
#   cmake -S HCP65/Tests/TestWindowLib65 -B build/TestWindowLib65 -DCMAKE_BUILD_TYPE=Debug
#   cmake --build build/TestWindowLib65
#   ctest --test-dir build/TestWindowLib65 -V
#
# Add -DBASELIB_ASAN=ON for AddressSanitizer and LeakSanitizer.
#
# The targets are read from TestWindowLib65.sln (codaphela_solution): the libraries its GCC-x64 rows build, each
# one's sources from its .vcxproj, so Visual Studio stays the source of truth.  Building re-runs the configure step
# when the solution or a project changes.  Test directories can contain .cpp files that are test data, so never glob
# *.cpp to find sources.

cmake_minimum_required(VERSION 3.24)
project(TestWindowLib65 CXX)


get_filename_component(HCP65_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
include("${CMAKE_CURRENT_SOURCE_DIR}/../../../CommonLibraries/CMake/Codaphela.cmake")

set(HCP65_LIBRARIES_DIR "${HCP65_ROOT}/Libraries")

codaphela_options("${COMMON_DIR}" "${HCP65_LIBRARIES_DIR}")

codaphela_solution("${CMAKE_CURRENT_SOURCE_DIR}/TestWindowLib65.sln" TESTS TestWindowLib65)
