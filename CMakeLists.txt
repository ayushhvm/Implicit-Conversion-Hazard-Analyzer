cmake_minimum_required(VERSION 3.13)
project(ImplicitAnalyzer C CXX)

# ── C++ Standard ─────────────────────────────────────────────────────────────
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ── LLVM / Clang packages ─────────────────────────────────────────────────────
# macOS (Homebrew): cmake -DCMAKE_PREFIX_PATH="$(brew --prefix llvm)" ..
# Linux  (apt):    cmake ..   (finds system LLVM automatically)
find_package(LLVM REQUIRED CONFIG)
find_package(Clang REQUIRED CONFIG)

message(STATUS "Found LLVM ${LLVM_PACKAGE_VERSION}")
message(STATUS "LLVM include dirs: ${LLVM_INCLUDE_DIRS}")
message(STATUS "Clang include dirs: ${CLANG_INCLUDE_DIRS}")

include_directories(SYSTEM ${LLVM_INCLUDE_DIRS})
include_directories(SYSTEM ${CLANG_INCLUDE_DIRS})

add_definitions(${LLVM_DEFINITIONS})

# ── Executable ───────────────────────────────────────────────────────────────
add_executable(analyzer main.cpp)

# LLVM/Clang require RTTI to be disabled when linking against their libraries
target_compile_options(analyzer PRIVATE -fno-rtti)

# ── Link Libraries ───────────────────────────────────────────────────────────
# Full set needed for LibTooling on macOS and Linux
target_link_libraries(analyzer
  PRIVATE
    clangTooling
    clangToolingCore
    clangFrontend
    clangFrontendTool
    clangSerialization
    clangDriver
    clangParse
    clangSema
    clangAnalysis
    clangAST
    clangASTMatchers
    clangEdit
    clangLex
    clangBasic
    LLVMSupport
    LLVMOption
    LLVMFrontendOpenMP
)
