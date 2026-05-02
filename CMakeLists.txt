cmake_minimum_required(VERSION 3.13)
project(ImplicitAnalyzer)

find_package(LLVM REQUIRED CONFIG)
find_package(Clang REQUIRED CONFIG)

include_directories(${LLVM_INCLUDE_DIRS})
include_directories(${CLANG_INCLUDE_DIRS})

add_definitions(${LLVM_DEFINITIONS})

add_executable(analyzer main.cpp)

target_link_libraries(analyzer
  clangTooling
  clangBasic
  clangASTMatchers
)
