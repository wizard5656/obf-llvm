# ═══════════════════════════════════════════════════════════════
# OBF-LLVM — Advanced Object File Obfuscation Tool
# Top-level CMake Configuration
# ═══════════════════════════════════════════════════════════════
# Purpose: Build all LLVM IR pass plugins and runtime libraries
# LLVM API Version: 16+
# Build System: CMake 3.20+
# ═══════════════════════════════════════════════════════════════

cmake_minimum_required(VERSION 3.20)
project(OBF-LLVM
    VERSION 1.0.0
    DESCRIPTION "Advanced LLVM-based Object File Obfuscation Tool"
    LANGUAGES C CXX
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# ── LLVM Discovery ──────────────────────────────────────────
find_package(LLVM REQUIRED CONFIG)
message(STATUS "Found LLVM ${LLVM_PACKAGE_VERSION}")
message(STATUS "Using LLVMConfig.cmake in: ${LLVM_DIR}")

list(APPEND CMAKE_MODULE_PATH "${LLVM_CMAKE_DIR}")
include(AddLLVM)

# LLVM definitions and include paths
separate_arguments(LLVM_DEFINITIONS_LIST NATIVE_COMMAND ${LLVM_DEFINITIONS})
add_definitions(${LLVM_DEFINITIONS_LIST})
include_directories(${LLVM_INCLUDE_DIRS})
include_directories(${CMAKE_SOURCE_DIR}/passes)

# ── Compiler Flags ──────────────────────────────────────────
if(MSVC)
    add_compile_options(/W4 /WX- /EHsc)
else()
    add_compile_options(-Wall -Wextra -Wpedantic -fPIC)
endif()

# ── ReportCollector (shared library for all passes) ─────────
add_library(ReportCollector STATIC
    passes/ReportCollector.cpp
)
target_include_directories(ReportCollector PUBLIC ${CMAKE_SOURCE_DIR}/passes)

# ── LLVM Pass Plugins ──────────────────────────────────────
# Each pass is built as a loadable module for `opt -load-pass-plugin`

# InstructionSubstitution Pass
add_llvm_pass_plugin(InstructionSubstitution
    passes/InstructionSubstitution/Substitution.cpp
    DEPENDS ReportCollector
)
target_link_libraries(InstructionSubstitution PRIVATE ReportCollector)

# StringEncryption Pass
add_llvm_pass_plugin(StringEncryption
    passes/StringEncryption/StringEncryption.cpp
    DEPENDS ReportCollector
)
target_link_libraries(StringEncryption PRIVATE ReportCollector)

# BogusControlFlow Pass
add_llvm_pass_plugin(BogusControlFlow
    passes/BogusControlFlow/BogusControlFlow.cpp
    DEPENDS ReportCollector
)
target_link_libraries(BogusControlFlow PRIVATE ReportCollector)

# ControlFlowFlattening Pass
add_llvm_pass_plugin(ControlFlowFlattening
    passes/ControlFlowFlattening/Flattening.cpp
    DEPENDS ReportCollector
)
target_link_libraries(ControlFlowFlattening PRIVATE ReportCollector)

# DeadCodeInjection Pass
add_llvm_pass_plugin(DeadCodeInjection
    passes/DeadCodeInjection/DeadCode.cpp
    DEPENDS ReportCollector
)
target_link_libraries(DeadCodeInjection PRIVATE ReportCollector)

# FunctionSplitter Pass
add_llvm_pass_plugin(FunctionSplitter
    passes/FunctionSplitter/FunctionSplit.cpp
    DEPENDS ReportCollector
)
target_link_libraries(FunctionSplitter PRIVATE ReportCollector)

# AntiDebug Pass
add_llvm_pass_plugin(AntiDebug
    passes/AntiReverse/AntiDebug.cpp
    DEPENDS ReportCollector
)
target_link_libraries(AntiDebug PRIVATE ReportCollector)

# AntiVM Pass
add_llvm_pass_plugin(AntiVM
    passes/AntiReverse/AntiVM.cpp
    DEPENDS ReportCollector
)
target_link_libraries(AntiVM PRIVATE ReportCollector)

# PatchDetect Pass
add_llvm_pass_plugin(PatchDetect
    passes/AntiReverse/PatchDetect.cpp
    DEPENDS ReportCollector
)
target_link_libraries(PatchDetect PRIVATE ReportCollector)

# DataObfuscation Pass
add_llvm_pass_plugin(DataObfuscation
    passes/DataObfuscation/DataObf.cpp
    DEPENDS ReportCollector
)
target_link_libraries(DataObfuscation PRIVATE ReportCollector)

# Virtualizer Pass
add_llvm_pass_plugin(Virtualizer
    passes/Virtualizer/MicroVM.cpp
    passes/Virtualizer/Lifter.cpp
    passes/Virtualizer/InterpreterStub.cpp
    DEPENDS ReportCollector
)
target_link_libraries(Virtualizer PRIVATE ReportCollector)

# ── Runtime Support Libraries ──────────────────────────────
add_library(obf_runtime STATIC
    runtime/string_decrypt.c
    runtime/checksum.c
)
target_include_directories(obf_runtime PUBLIC ${CMAKE_SOURCE_DIR}/runtime)

if(UNIX)
    add_library(obf_runtime_linux STATIC
        runtime/anti_debug_linux.c
    )
endif()

if(WIN32)
    add_library(obf_runtime_win STATIC
        runtime/anti_debug_win.c
    )
endif()

add_library(obf_vm_runtime STATIC
    runtime/vm_interpreter.c
)

# ── Reporter Library ───────────────────────────────────────
add_library(Reporter STATIC
    reporter/ReportCollector.cpp
    reporter/JSONReporter.cpp
    reporter/HTMLReporter.cpp
)
target_include_directories(Reporter PUBLIC ${CMAKE_SOURCE_DIR}/reporter)

# ── Install Targets ────────────────────────────────────────
install(TARGETS ReportCollector obf_runtime obf_vm_runtime
    ARCHIVE DESTINATION lib
    LIBRARY DESTINATION lib
)

install(DIRECTORY reporter/templates/
    DESTINATION share/obf-llvm/templates
)

message(STATUS "OBF-LLVM build configured successfully")
message(STATUS "  LLVM Version: ${LLVM_PACKAGE_VERSION}")
message(STATUS "  Build Type:   ${CMAKE_BUILD_TYPE}")
message(STATUS "  Platform:     ${CMAKE_SYSTEM_NAME}")
