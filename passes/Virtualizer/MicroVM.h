// ═══════════════════════════════════════════════════════════════
// MicroVM.h — Custom Bytecode ISA Definition
// ═══════════════════════════════════════════════════════════════
// Purpose: Define a small custom bytecode instruction set for
//          virtualization-based obfuscation
// Algorithm: 18-opcode stack-based virtual machine
// LLVM API Version: 16+ (New Pass Manager)
// Technique: Code virtualization / VM-based protection
// ═══════════════════════════════════════════════════════════════

#ifndef OBF_LLVM_MICRO_VM_H
#define OBF_LLVM_MICRO_VM_H

#include <cstdint>
#include <string>
#include <vector>

namespace obf {

// ═══════════════════════════════════════════════════════════════
// MicroVM Instruction Set Architecture
// Stack-based VM with 18 opcodes
// ═══════════════════════════════════════════════════════════════
enum class VMOpcode : uint8_t {
    VM_PUSH  = 0x01, // Push immediate value onto stack
    VM_POP   = 0x02, // Pop top of stack (discard)
    VM_ADD   = 0x03, // Pop two, push sum
    VM_SUB   = 0x04, // Pop two, push difference (second - first)
    VM_MUL   = 0x05, // Pop two, push product
    VM_DIV   = 0x06, // Pop two, push quotient
    VM_AND   = 0x07, // Pop two, push bitwise AND
    VM_OR    = 0x08, // Pop two, push bitwise OR
    VM_XOR   = 0x09, // Pop two, push bitwise XOR
    VM_NOT   = 0x0A, // Pop one, push bitwise NOT
    VM_JMP   = 0x0B, // Unconditional jump to address
    VM_JZ    = 0x0C, // Jump if top of stack is zero
    VM_JNZ   = 0x0D, // Jump if top of stack is non-zero
    VM_CALL  = 0x0E, // Push return address, jump to target
    VM_RET   = 0x0F, // Pop return address, jump to it
    VM_LOAD  = 0x10, // Load from memory[address on stack]
    VM_STORE = 0x11, // Store value at memory[address on stack]
    VM_CMP   = 0x12, // Compare top two values, push result flags
    VM_HALT  = 0xFF  // Stop execution
};

// Single VM instruction
struct VMInstruction {
    VMOpcode opcode;
    int64_t operand;     // Immediate value (for PUSH, JMP, etc.)
    std::string label;   // Optional label for debugging

    VMInstruction(VMOpcode op, int64_t imm = 0,
                  const std::string &lbl = "")
        : opcode(op), operand(imm), label(lbl) {}
};

// Bytecode program for one virtualized function
struct VMProgram {
    std::string functionName;
    std::vector<VMInstruction> instructions;
    std::vector<uint8_t> encodedBytecode; // Serialized form
    size_t localMemorySize = 256;         // Local memory for LOAD/STORE

    // Encode instructions to binary bytecode
    void encode();
    // Decode binary bytecode back to instructions (for debugging)
    void decode(const std::vector<uint8_t> &bytecode);

    size_t bytecodeSizeBytes() const { return encodedBytecode.size(); }
};

// ═══════════════════════════════════════════════════════════════
// MicroVM ISA Utilities
// ═══════════════════════════════════════════════════════════════

/// Get human-readable name for an opcode
const char *opcodeToString(VMOpcode op);

/// Get the encoded size of an instruction (1 byte opcode + operand)
size_t instructionSize(VMOpcode op);

} // namespace obf

#endif // OBF_LLVM_MICRO_VM_H
