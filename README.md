# 🛡 OBF-LLVM — Advanced Object File Obfuscation

<div align="center">

![Version](https://img.shields.io/badge/version-1.0.0-blue)
![LLVM](https://img.shields.io/badge/LLVM-16%2B-orange)
![Platform](https://img.shields.io/badge/platform-Linux%20%7C%20Windows-green)
![License](https://img.shields.io/badge/license-MIT-purple)

**An advanced object file obfuscation framework using LLVM passes for maximum reverse-engineering resistance.**

</div>

---

## 📋 Features

| Category | Techniques |
|----------|-----------|
| 🔀 **Control Flow** | Bogus Control Flow (5 opaque predicates), Control Flow Flattening (switch dispatcher), Dead Code Injection (SHA256-named fakes), Function Splitting (CodeExtractor + indirect calls) |
| ⚙️ **Instruction Level** | Arithmetic Substitution (ADD/SUB/MUL/AND/OR/XOR), Mixed Boolean-Arithmetic (MBA depth 1-5), Constant Unfolding |
| 🔐 **String Encryption** | XOR (CSPRNG key), AES-128, String Splitting, Stack Construction |
| 📊 **Data Obfuscation** | Global Variable XOR-Splitting, Constant Unfolding (3 strategies) |
| 🛡 **Anti-Reversing** | Anti-Debug (ptrace / IsDebuggerPresent / RDTSC / NtQuery), Anti-VM (CPUID hypervisor bit), Patch Detection (CRC32 self-check) |
| 💻 **Virtualization** | Custom 18-opcode MicroVM ISA, LLVM IR → Bytecode Lifter, Embedded Interpreter |
| 📈 **Reporting** | JSON / HTML / TXT reports, Resistance Score (0-100, A+ to D), SVG gauge charts |

## 🚀 Quick Start

### Prerequisites

- **LLVM 16+** / **Clang 16+**
- **CMake 3.20+**
- **Python 3.10+**
- A C/C++ linker (`gcc`, `lld`, or `link.exe`)

### Build

```bash
# Clone
git clone https://github.com/your-repo/obf-llvm.git
cd obf-llvm

# Build LLVM pass plugins
cmake -B build -S . -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)

# Install Python dependencies
pip install -r requirements.txt
```

### Usage

```bash
# Basic (Level 3 — balanced protection)
python obfllvm.py --input hello.c --output hello_obf --level 3

# Maximum protection (Level 5 — all passes + virtualization)
python obfllvm.py --input app.c --output app_obf --level 5

# Custom pass selection
python obfllvm.py --input app.c --output app_obf \
    --bcf --bcf-prob 0.8 \
    --cff --sub --sub-depth 4 \
    --str-enc --str-method all \
    --anti-debug --anti-patch \
    --dead-code --dead-count 20

# Windows target with HTML report
python obfllvm.py --input app.c --output app.exe \
    --platform win --level 4 \
    --report-format html --report-out ./reports/

# Reproducible builds
python obfllvm.py --input app.c --output app_obf \
    --level 3 --seed 42 --keep-ir --verbose

# Multi-cycle obfuscation
python obfllvm.py --input app.c --output app_obf \
    --level 4 --cycles 3
```

## ⚙️ CLI Options

| Flag | Description | Default |
|------|-------------|---------|
| `--input` | Input .c, .cpp, or .o file | *Required* |
| `--output` | Output binary name | *Required* |
| `--platform` | Target: `win`, `linux`, `both` | `linux` |
| `--arch` | Architecture: `x86_64`, `x86` | `x86_64` |
| `--level` | Obfuscation level 1-5 | `3` |
| `--bcf` | Enable Bogus Control Flow | off |
| `--bcf-prob` | BCF probability 0.0-1.0 | `0.75` |
| `--bcf-loops` | BCF loop count | `2` |
| `--cff` | Enable Control Flow Flattening | off |
| `--sub` | Enable Instruction Substitution | off |
| `--sub-depth` | MBA substitution depth 1-5 | `2` |
| `--str-enc` | Enable String Encryption | off |
| `--str-method` | `xor`, `aes`, `split`, `stack`, `all` | `all` |
| `--anti-debug` | Enable anti-debugging checks | off |
| `--anti-vm` | Enable VM/sandbox detection | off |
| `--anti-patch` | Enable CRC self-check | off |
| `--dead-code` | Enable Dead Code Injection | off |
| `--dead-count` | Number of fake functions | `10` |
| `--virtualize` | Enable VM-based obfuscation | off |
| `--virt-funcs` | Functions to virtualize (comma-sep) | all |
| `--split-funcs` | Enable Function Splitting | off |
| `--cycles` | Obfuscation repeat cycles | `1` |
| `--seed` | Random seed (0 = random) | `0` |
| `--keep-ir` | Save intermediate LLVM IR | off |
| `--keep-bc` | Save LLVM bitcode | off |
| `--report-format` | `json`, `html`, `txt`, `all` | `all` |
| `--report-out` | Report output directory | `./obf_report/` |
| `--verbose` | Detailed pipeline output | off |
| `--dry-run` | Show pipeline without executing | off |

## 📊 Obfuscation Levels

| Level | Passes | Use Case |
|-------|--------|----------|
| **1** | BCF (30%), Substitution (depth 1), XOR string enc | Development/testing |
| **2** | Level 1 + CFF, Dead Code (5), Depth 2 | Internal releases |
| **3** | Level 2 + Anti-debug, Split funcs, All string methods, Depth 3 | Production builds |
| **4** | Level 3 + Anti-VM, Anti-patch, Dead Code (20), Depth 4 | High-security builds |
| **5** | Level 4 + Virtualization, BCF 95%, Depth 5 | Maximum protection |

## 🏗 Project Structure

```
obf-llvm/
├── CMakeLists.txt                     # Build system
├── obfllvm.py                         # Python CLI orchestrator
├── requirements.txt                   # Python dependencies
├── passes/
│   ├── ReportCollector.h/.cpp         # Thread-safe statistics collector
│   ├── InstructionSubstitution/       # Arithmetic & MBA substitution
│   ├── StringEncryption/              # XOR/AES/split/stack encryption
│   ├── BogusControlFlow/              # Opaque predicates & fake branches
│   ├── ControlFlowFlattening/         # Switch-dispatcher transformation
│   ├── DeadCodeInjection/             # Fake function generation
│   ├── FunctionSplitter/              # Function splitting + indirect calls
│   ├── AntiReverse/                   # Anti-debug, Anti-VM, Patch detection
│   ├── DataObfuscation/               # Global splitting, constant unfolding
│   └── Virtualizer/                   # MicroVM ISA, Lifter, Interpreter
├── runtime/
│   ├── string_decrypt.c              # Runtime string decryption stubs
│   ├── vm_interpreter.c              # MicroVM C interpreter
│   ├── anti_debug_linux.c            # Linux anti-debugging runtime
│   ├── anti_debug_win.c              # Windows anti-debugging runtime
│   └── checksum.c                    # CRC32 integrity utilities
├── reporter/
│   ├── JSONReporter.cpp              # JSON report generation
│   └── HTMLReporter.cpp              # Self-contained HTML report
├── tests/
│   └── test_samples/                 # Test C/C++ programs
└── .github/
    └── workflows/ci.yml              # CI/CD pipeline
```

## 📈 Reports

Reports are generated in three formats:

- **JSON** — Machine-readable, includes SHA256 hashes, all counters
- **HTML** — Self-contained dark-themed page with SVG gauge chart and interactive sections
- **TXT** — Simple plaintext summary

Each report includes a **Resistance Score** (0-100) graded A+ to D, computed from pass coverage.

## 🔧 Architecture

### Pass Pipeline

```
Source Code (.c/.cpp)
    ├──▸ clang -emit-llvm  →  LLVM IR (.bc)
    ├──▸ opt + Passes      →  Obfuscated IR
    │    ├── InstructionSubstitution
    │    ├── StringEncryption
    │    ├── BogusControlFlow
    │    ├── ControlFlowFlattening
    │    ├── DeadCodeInjection
    │    ├── FunctionSplitter
    │    ├── DataObfuscation
    │    ├── AntiDebug / AntiVM / PatchDetect
    │    └── Virtualizer
    ├──▸ llc               →  Object Code (.o)
    └──▸ Linker            →  Final Binary
```

### Virtualizer Flow

```
Function IR  →  IRLifter  →  VMProgram  →  encode()  →  Bytecode (global const)
                                                              ↓
Function body replaced with:  call __obf_vm_interpret(bytecode, args)
```

## 📜 License

MIT License. See [LICENSE](LICENSE) for details.

---

<div align="center">
<sub>Built with ❤️ using LLVM — Making reverse engineering a nightmare since 2024</sub>
</div>
