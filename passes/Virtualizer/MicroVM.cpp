// ═══════════════════════════════════════════════════════════════
// MicroVM.cpp — Custom Bytecode ISA Implementation
// ═══════════════════════════════════════════════════════════════
// Purpose: Encoding/decoding of MicroVM bytecode programs
// LLVM API Version: 16+
// ═══════════════════════════════════════════════════════════════

#include "MicroVM.h"
#include <cstring>

namespace obf {

const char *opcodeToString(VMOpcode op) {
    switch (op) {
    case VMOpcode::VM_PUSH:  return "PUSH";
    case VMOpcode::VM_POP:   return "POP";
    case VMOpcode::VM_ADD:   return "ADD";
    case VMOpcode::VM_SUB:   return "SUB";
    case VMOpcode::VM_MUL:   return "MUL";
    case VMOpcode::VM_DIV:   return "DIV";
    case VMOpcode::VM_AND:   return "AND";
    case VMOpcode::VM_OR:    return "OR";
    case VMOpcode::VM_XOR:   return "XOR";
    case VMOpcode::VM_NOT:   return "NOT";
    case VMOpcode::VM_JMP:   return "JMP";
    case VMOpcode::VM_JZ:    return "JZ";
    case VMOpcode::VM_JNZ:   return "JNZ";
    case VMOpcode::VM_CALL:  return "CALL";
    case VMOpcode::VM_RET:   return "RET";
    case VMOpcode::VM_LOAD:  return "LOAD";
    case VMOpcode::VM_STORE: return "STORE";
    case VMOpcode::VM_CMP:   return "CMP";
    case VMOpcode::VM_HALT:  return "HALT";
    default:                  return "UNKNOWN";
    }
}

size_t instructionSize(VMOpcode op) {
    switch (op) {
    // Instructions with 8-byte immediate operand
    case VMOpcode::VM_PUSH:
    case VMOpcode::VM_JMP:
    case VMOpcode::VM_JZ:
    case VMOpcode::VM_JNZ:
    case VMOpcode::VM_CALL:
        return 1 + 8; // opcode + 64-bit immediate

    // Instructions with no operand
    case VMOpcode::VM_POP:
    case VMOpcode::VM_ADD:
    case VMOpcode::VM_SUB:
    case VMOpcode::VM_MUL:
    case VMOpcode::VM_DIV:
    case VMOpcode::VM_AND:
    case VMOpcode::VM_OR:
    case VMOpcode::VM_XOR:
    case VMOpcode::VM_NOT:
    case VMOpcode::VM_RET:
    case VMOpcode::VM_LOAD:
    case VMOpcode::VM_STORE:
    case VMOpcode::VM_CMP:
    case VMOpcode::VM_HALT:
        return 1; // opcode only

    default:
        return 1;
    }
}

void VMProgram::encode() {
    encodedBytecode.clear();

    for (const auto &inst : instructions) {
        encodedBytecode.push_back(static_cast<uint8_t>(inst.opcode));

        size_t iSize = instructionSize(inst.opcode);
        if (iSize > 1) {
            // Encode 64-bit operand in little-endian
            int64_t val = inst.operand;
            for (int i = 0; i < 8; i++) {
                encodedBytecode.push_back(
                    static_cast<uint8_t>(val & 0xFF));
                val >>= 8;
            }
        }
    }
}

void VMProgram::decode(const std::vector<uint8_t> &bytecode) {
    instructions.clear();
    size_t pos = 0;

    while (pos < bytecode.size()) {
        VMOpcode op = static_cast<VMOpcode>(bytecode[pos]);
        pos++;

        int64_t operand = 0;
        size_t iSize = instructionSize(op);
        if (iSize > 1 && pos + 8 <= bytecode.size()) {
            // Decode 64-bit little-endian operand
            for (int i = 7; i >= 0; i--) {
                operand = (operand << 8) | bytecode[pos + i];
            }
            pos += 8;
        }

        instructions.emplace_back(op, operand);

        if (op == VMOpcode::VM_HALT) break;
    }
}

} // namespace obf
