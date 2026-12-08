# Linux build of TestCppCompiler65Lib (BaseLib + TestLib + StandardLib + ThreadLib + MicroprocessorLib + AssemblerLib +
# Assembler65Lib + CppCompilerLib + CppCompiler65Lib + TestCppCompiler65Lib): the C++ compiler's tests that compile
# 65 code, assemble it and run it on the 65C64's and the W65C816's simulators.  The front end's are CommonLibraries'
# TestCppCompilerLib.
#
# Builds 32-bit (-m32, needs g++-multilib) by default.  Add -DBASELIB_64=ON
# for a 64-bit build, in its own build directory:
#
#   cmake -S HCP65/Tests/TestCppCompiler65Lib -B build/TestCppCompiler65Lib64 -DBASELIB_64=ON
#   cmake --build build/TestCppCompiler65Lib64
#
# Run it from its folder, whole, or in parts side by side: python3 ../CommonLibraries/Tests/RunParallel.py
# Tests/TestCppCompiler65Lib -exe <the program>, from HCP65.
#
# The targets are read from TestCppCompiler65Lib.sln (codaphela_solution): the libraries its GCC-x64 rows build, each
# one's sources from its .vcxproj, so Visual Studio stays the source of truth.  Test directories can contain .cpp
# files that are test data, so never glob *.cpp to find sources.

cmake_minimum_required(VERSION 3.24)
project(TestCppCompiler65Lib CXX)


get_filename_component(HCP65_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
include("${CMAKE_CURRENT_SOURCE_DIR}/../../../CommonLibraries/CMake/Codaphela.cmake")

set(HCP65_LIBRARIES_DIR "${HCP65_ROOT}/Libraries")

codaphela_options("${COMMON_DIR}" "${HCP65_LIBRARIES_DIR}")

codaphela_solution("${CMAKE_CURRENT_SOURCE_DIR}/TestCppCompiler65Lib.sln" TESTS TestCppCompiler65Lib)
