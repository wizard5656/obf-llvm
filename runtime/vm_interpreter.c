/* ═══════════════════════════════════════════════════════════════
 * vm_interpreter.c — MicroVM Runtime Interpreter
 * ═══════════════════════════════════════════════════════════════
 * Purpose: Standalone C implementation of the MicroVM interpreter
 *          for linking into obfuscated binaries
 * Algorithm: Stack-based VM with fetch-decode-execute loop
 * ISA: 18 opcodes (PUSH, POP, ADD, SUB, MUL, DIV, AND, OR,
 *      XOR, NOT, JMP, JZ, JNZ, CALL, RET, LOAD, STORE, CMP)
 * ═══════════════════════════════════════════════════════════════ */

#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>

/* ── Opcode Definitions ─────────────────────────────────────── */
#define VM_PUSH  0x01
#define VM_POP   0x02
#define VM_ADD   0x03
#define VM_SUB   0x04
#define VM_MUL   0x05
#define VM_DIV   0x06
#define VM_AND   0x07
#define VM_OR    0x08
#define VM_XOR   0x09
#define VM_NOT   0x0A
#define VM_JMP   0x0B
#define VM_JZ    0x0C
#define VM_JNZ   0x0D
#define VM_CALL  0x0E
#define VM_RET   0x0F
#define VM_LOAD  0x10
#define VM_STORE 0x11
#define VM_CMP   0x12
#define VM_HALT  0xFF

#define VM_STACK_SIZE  256
#define VM_MEMORY_SIZE 256
#define VM_CALL_STACK  64

/* ── Read 64-bit little-endian immediate ───────────────────── */
static int64_t read_imm64(const uint8_t *bytecode, size_t offset) {
    int64_t val = 0;
    for (int i = 7; i >= 0; i--) {
        val = (val << 8) | bytecode[offset + 1 + i];
    }
    return val;
}

/* ═══════════════════════════════════════════════════════════════
 * Main VM Interpreter
 * ═══════════════════════════════════════════════════════════════ */
int64_t obf_vm_run(const uint8_t *bytecode, size_t bc_len,
                    const int64_t *args, size_t num_args) {
    int64_t stack[VM_STACK_SIZE];
    int64_t memory[VM_MEMORY_SIZE];
    int64_t call_stack[VM_CALL_STACK];

    size_t sp = 0;        /* Stack pointer */
    size_t pc = 0;        /* Program counter */
    size_t csp = 0;       /* Call stack pointer */

    /* Initialize memory with arguments */
    for (size_t i = 0; i < VM_MEMORY_SIZE; i++) memory[i] = 0;
    for (size_t i = 0; i < num_args && i < VM_MEMORY_SIZE; i++) {
        memory[i] = args[i];
    }

    /* Fetch-Decode-Execute loop */
    while (pc < bc_len) {
        uint8_t opcode = bytecode[pc];

        switch (opcode) {
        case VM_PUSH: {
            int64_t val = read_imm64(bytecode, pc);
            if (sp < VM_STACK_SIZE) stack[sp++] = val;
            pc += 9;
            break;
        }

        case VM_POP:
            if (sp > 0) sp--;
            pc++;
            break;

        case VM_ADD:
            if (sp >= 2) {
                int64_t b = stack[--sp];
                int64_t a = stack[--sp];
                stack[sp++] = a + b;
            }
            pc++;
            break;

        case VM_SUB:
            if (sp >= 2) {
                int64_t b = stack[--sp];
                int64_t a = stack[--sp];
                stack[sp++] = a - b;
            }
            pc++;
            break;

        case VM_MUL:
            if (sp >= 2) {
                int64_t b = stack[--sp];
                int64_t a = stack[--sp];
                stack[sp++] = a * b;
            }
            pc++;
            break;

        case VM_DIV:
            if (sp >= 2) {
                int64_t b = stack[--sp];
                int64_t a = stack[--sp];
                stack[sp++] = (b != 0) ? (a / b) : 0;
            }
            pc++;
            break;

        case VM_AND:
            if (sp >= 2) {
                int64_t b = stack[--sp];
                int64_t a = stack[--sp];
                stack[sp++] = a & b;
            }
            pc++;
            break;

        case VM_OR:
            if (sp >= 2) {
                int64_t b = stack[--sp];
                int64_t a = stack[--sp];
                stack[sp++] = a | b;
            }
            pc++;
            break;

        case VM_XOR:
            if (sp >= 2) {
                int64_t b = stack[--sp];
                int64_t a = stack[--sp];
                stack[sp++] = a ^ b;
            }
            pc++;
            break;

        case VM_NOT:
            if (sp >= 1) {
                stack[sp - 1] = ~stack[sp - 1];
            }
            pc++;
            break;

        case VM_JMP: {
            int64_t target = read_imm64(bytecode, pc);
            pc = (size_t)target;
            break;
        }

        case VM_JZ: {
            int64_t target = read_imm64(bytecode, pc);
            if (sp > 0 && stack[--sp] == 0) {
                pc = (size_t)target;
            } else {
                pc += 9;
            }
            break;
        }

        case VM_JNZ: {
            int64_t target = read_imm64(bytecode, pc);
            if (sp > 0 && stack[--sp] != 0) {
                pc = (size_t)target;
            } else {
                pc += 9;
            }
            break;
        }

        case VM_CALL: {
            int64_t target = read_imm64(bytecode, pc);
            if (csp < VM_CALL_STACK) {
                call_stack[csp++] = (int64_t)(pc + 9);
            }
            pc = (size_t)target;
            break;
        }

        case VM_RET:
            if (csp > 0) {
                pc = (size_t)call_stack[--csp];
            } else {
                /* Return from top-level: return top of stack */
                return (sp > 0) ? stack[sp - 1] : 0;
            }
            break;

        case VM_LOAD:
            if (sp >= 1) {
                int64_t addr = stack[--sp];
                if (addr >= 0 && (size_t)addr < VM_MEMORY_SIZE) {
                    stack[sp++] = memory[addr];
                } else {
                    stack[sp++] = 0;
                }
            }
            pc++;
            break;

        case VM_STORE:
            if (sp >= 2) {
                int64_t addr = stack[--sp];
                int64_t val = stack[--sp];
                if (addr >= 0 && (size_t)addr < VM_MEMORY_SIZE) {
                    memory[addr] = val;
                }
            }
            pc++;
            break;

        case VM_CMP:
            if (sp >= 2) {
                int64_t b = stack[--sp];
                int64_t a = stack[--sp];
                if (a < b) stack[sp++] = -1;
                else if (a == b) stack[sp++] = 0;
                else stack[sp++] = 1;
            }
            pc++;
            break;

        case VM_HALT:
            return (sp > 0) ? stack[sp - 1] : 0;

        default:
            /* Unknown opcode — halt */
            return (sp > 0) ? stack[sp - 1] : 0;
        }
    }

    return (sp > 0) ? stack[sp - 1] : 0;
}
