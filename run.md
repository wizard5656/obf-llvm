# OBF-LLVM — How to Run

## Prerequisites

### 1. Install Required Software

```powershell
# Install LLVM (clang compiler)
winget install LLVM.LLVM --accept-package-agreements

# Install CMake (build system)
winget install Kitware.CMake --accept-package-agreements

# Install VS Build Tools (C++ headers & linker)
winget install Microsoft.VisualStudio.2022.BuildTools --accept-package-agreements --override "--quiet --add Microsoft.VisualStudio.Workload.VCTools --add Microsoft.VisualStudio.Component.Windows11SDK.22621 --includeRecommended"

# Install Python dependencies
pip install click rich jinja2 matplotlib numpy
```

> **Note:** After installing, **restart PowerShell** so the new PATH entries take effect.

---

## Quick Start (One Command)

```powershell
cd C:\Users\ompin\OneDrive\Desktop\ompingle\obf-llvm

# Set up MSVC environment + run obfuscation on hello.c
cmd /c "call `"C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat`" >nul 2>&1 && set" | ForEach-Object { if ($_ -match '^([^=]+)=(.*)$') { [System.Environment]::SetEnvironmentVariable($matches[1], $matches[2], 'Process') } }; $env:Path += ";C:\Program Files\LLVM\bin;C:\Program Files\CMake\bin"; python obfllvm.py --input tests/test_samples/hello.c --output hello_obf --level 3 --verbose
```

---

## Step-by-Step Run Commands

### Step 1: Set Up Build Environment

Open PowerShell and run:

```powershell
# Navigate to project
cd C:\Users\ompin\OneDrive\Desktop\ompingle\obf-llvm

# Load MSVC environment (needed for clang to find Windows headers)
cmd /c "call `"C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat`" >nul 2>&1 && set" | ForEach-Object { if ($_ -match '^([^=]+)=(.*)$') { [System.Environment]::SetEnvironmentVariable($matches[1], $matches[2], 'Process') } }

# Add LLVM and CMake to PATH
$env:Path += ";C:\Program Files\LLVM\bin;C:\Program Files\CMake\bin"
```

### Step 2: Verify Tools

```powershell
clang --version
cmake --version
python --version
```

### Step 3: Run Obfuscation

#### Basic Run (Level 3 — Standard Protection)
```powershell
python obfllvm.py --input tests/test_samples/hello.c --output hello_obf --level 3 --verbose
```

#### Maximum Protection (Level 5)
```powershell
python obfllvm.py --input tests/test_samples/crypto_sample.cpp --output crypto_obf --level 5 --verbose
```

#### Minimal Protection (Level 1)
```powershell
python obfllvm.py --input tests/test_samples/hello.c --output hello_min --level 1
```

#### Dry Run (Preview Only — No Compilation)
```powershell
python obfllvm.py --input tests/test_samples/hello.c --output test --level 5 --dry-run
```

### Step 4: Run the Compiled Binary

```powershell
.\hello_obf.exe
```

### Step 5: View Reports

```powershell
# Open HTML report in browser
Start-Process obf_report\report.html

# View text report in terminal
Get-Content obf_report\report.txt -Encoding UTF8

# View JSON report
Get-Content obf_report\report.json -Encoding UTF8
```

---

## Run All Test Samples

```powershell
# Test 1: hello.c (arithmetic + strings)
python obfllvm.py --input tests/test_samples/hello.c --output hello_obf --level 3 --verbose
.\hello_obf.exe

# Test 2: crypto_sample.cpp (crypto functions)
python obfllvm.py --input tests/test_samples/crypto_sample.cpp --output crypto_obf --level 5 --verbose
.\crypto_obf.exe

# Test 3: string_heavy.c (25+ sensitive strings)
python obfllvm.py --input tests/test_samples/string_heavy.c --output string_obf --level 2 --verbose
.\string_obf.exe

# Test 4: complex_loops.cpp (recursion, sorting)
python obfllvm.py --input tests/test_samples/complex_loops.cpp --output loops_obf --level 4 --verbose
.\loops_obf.exe
```

---

## CLI Options Reference

```
Usage: obfllvm.py [OPTIONS]

Required:
  --input PATH              Input C/C++ file or .o file
  --output TEXT              Output binary name

Protection Level:
  --level [1-5]             1=Minimal, 2=Basic, 3=Standard, 4=Strong, 5=Maximum

Individual Passes:
  --sub                     Instruction Substitution (MBA)
  --sub-depth [1-5]         MBA recursion depth (default: 2)
  --str-enc                 String Encryption
  --str-method [xor|aes|split|stack|all]
  --bcf                     Bogus Control Flow
  --bcf-prob FLOAT          BCF probability 0.0-1.0 (default: 0.75)
  --cff                     Control Flow Flattening
  --dead-code               Dead Code Injection
  --dead-count INT          Number of fake functions (default: 10)
  --split-funcs             Function Splitting
  --anti-debug              Anti-Debugging checks
  --anti-vm                 VM/Sandbox detection
  --anti-patch              Binary integrity CRC check
  --virtualize              MicroVM code virtualization
  --sym-obf                 Symbol obfuscation

Pipeline:
  --cycles INT              Obfuscation cycles (default: 1)
  --seed INT                Random seed for reproducibility
  --platform [win|linux|both]
  --arch [x86_64|x86]

Output:
  --keep-ir                 Save intermediate .ll file
  --keep-bc                 Save .bc file
  --report-format [json|html|txt|all]
  --report-out DIR          Report directory (default: ./obf_report/)
  --verbose                 Detailed output
  --dry-run                 Preview pipeline only
  -h, --help                Show help
```

---

## Protection Levels

| Level | Grade | Passes Enabled |
|-------|-------|----------------|
| 1 | F (15/100) | insn-sub, str-enc |
| 2 | D (43/100) | + bcf, cff, dead-code, data-obf |
| 3 | C (57/100) | + func-split, anti-debug |
| 4 | B (72/100) | + anti-vm, patch-detect, sym-obf |
| 5 | A+ (100/100) | + virtualize (all passes) |

---

## Generate Research Paper

```powershell
cd paper

# Generate all diagrams (8 PDF figures)
python generate_figures.py

# Compile LaTeX paper (run twice for references)
pdflatex -interaction=nonstopmode main.tex
pdflatex -interaction=nonstopmode main.tex

# Open the PDF
Start-Process main.pdf
```

---

## Troubleshooting

| Problem | Solution |
|---------|----------|
| `clang not found` | Restart PowerShell after LLVM install, or add `C:\Program Files\LLVM\bin` to PATH |
| `stdio.h not found` | Run the MSVC vcvars64.bat environment setup (Step 1) |
| `click module not found` | Run `pip install click rich jinja2` |
| `UnicodeEncodeError` | Already fixed in obfllvm.py — ensure you have the latest version |
| `opt/llc not found` | Normal on Windows — the CLI auto-detects and uses direct clang pipeline |
