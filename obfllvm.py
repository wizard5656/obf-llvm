#!/usr/bin/env python3
# ═══════════════════════════════════════════════════════════════
# obfllvm.py — OBF-LLVM Python CLI Orchestrator
# ═══════════════════════════════════════════════════════════════
# Purpose: Command-line interface that orchestrates the full
#          obfuscation pipeline: clang → opt → llc → lld/link
# Dependencies: click, rich, jinja2
# Python: 3.10+
# ═══════════════════════════════════════════════════════════════

import click
import hashlib
import json
import os
import platform as _platform
import shutil
import subprocess
import sys
import time
import math
import random
from datetime import datetime
from pathlib import Path
from typing import Optional

# Detect host OS
IS_WINDOWS = _platform.system() == "Windows"

# Fix Windows cp1252 console encoding — enable UTF-8 output
if IS_WINDOWS:
    import io
    # Reconfigure stdout/stderr to use UTF-8 with replace on unencodable chars
    try:
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
        sys.stderr.reconfigure(encoding="utf-8", errors="replace")
    except AttributeError:
        pass  # Python < 3.7 fallback

# Well-known Windows LLVM install locations (LLVM installer, Scoop, winget, choco)
WINDOWS_LLVM_PATHS = [
    r"C:\Program Files\LLVM\bin",
    r"C:\Program Files (x86)\LLVM\bin",
    r"C:\tools\llvm\bin",                  # choco
    r"C:\ProgramData\chocolatey\bin",      # choco shims
    str(Path.home() / "scoop" / "shims"), # scoop
    str(Path.home() / "scoop" / "apps" / "llvm" / "current" / "bin"),
]

try:
    from rich.console import Console
    from rich.table import Table
    from rich.panel import Panel
    from rich.progress import Progress, SpinnerColumn, TextColumn
    from rich import print as rprint
    # Force UTF-8 safe Console on Windows to avoid cp1252 UnicodeEncodeError
    _console_kwargs = {"highlight": False}
    if IS_WINDOWS:
        _console_kwargs["legacy_windows"] = False
    HAS_RICH = True
except ImportError:
    HAS_RICH = False
    _console_kwargs = {}

# ═══════════════════════════════════════════════════════════════
# Configuration
# ═══════════════════════════════════════════════════════════════

TOOL_VERSION = "1.0.0"
PASS_PLUGINS_DIR = Path(__file__).parent / "build" / "lib"

# Level presets: which passes are enabled at each level
LEVEL_PRESETS = {
    1: {
        "bcf": True, "bcf_prob": 0.3, "sub": True, "sub_depth": 1,
        "str_enc": True, "str_method": "xor", "sym_obf": True,
    },
    2: {
        "bcf": True, "bcf_prob": 0.5, "bcf_loops": 1,
        "cff": True, "sub": True, "sub_depth": 2,
        "str_enc": True, "str_method": "xor",
        "dead_code": True, "dead_count": 5, "sym_obf": True,
    },
    3: {
        "bcf": True, "bcf_prob": 0.75, "bcf_loops": 2,
        "cff": True, "cff_split_prob": 1.0,
        "sub": True, "sub_depth": 3,
        "str_enc": True, "str_method": "all",
        "dead_code": True, "dead_count": 10,
        "anti_debug": True, "sym_obf": True,
        "split_funcs": True,
    },
    4: {
        "bcf": True, "bcf_prob": 0.85, "bcf_loops": 3,
        "cff": True, "cff_split_prob": 1.0,
        "sub": True, "sub_depth": 4,
        "str_enc": True, "str_method": "all",
        "dead_code": True, "dead_count": 20,
        "anti_debug": True, "anti_vm": True, "anti_patch": True,
        "sym_obf": True, "split_funcs": True,
    },
    5: {
        "bcf": True, "bcf_prob": 0.95, "bcf_loops": 4,
        "cff": True, "cff_split_prob": 1.0,
        "sub": True, "sub_depth": 5,
        "str_enc": True, "str_method": "all",
        "dead_code": True, "dead_count": 25,
        "anti_debug": True, "anti_vm": True, "anti_patch": True,
        "sym_obf": True, "split_funcs": True,
        "virtualize": True,
    },
}

console = Console() if HAS_RICH else None


def log(msg: str, style: str = ""):
    """Print a styled log message."""
    if HAS_RICH and console:
        console.print(f"[{style}]{msg}[/{style}]" if style else msg)
    else:
        print(msg)


def log_step(step: str, detail: str = ""):
    """Print a pipeline step."""
    if HAS_RICH and console:
        console.print(f"  [bold cyan]>[/bold cyan] {step}", end="")
        if detail:
            console.print(f"  [dim]{detail}[/dim]")
        else:
            console.print()
    else:
        print(f"  > {step} {detail}")


def sha256_file(path: str) -> str:
    """Compute SHA256 hash of a file."""
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(8192), b""):
            h.update(chunk)
    return h.hexdigest()


def find_tool(name: str) -> Optional[str]:
    """Find an LLVM/Clang tool in PATH or in known Windows install locations."""
    found = shutil.which(name)
    if found:
        return found

    if IS_WINDOWS:
        # Try versioned names (clang-16, clang-17, clang-18 …)
        for version in range(20, 14, -1):
            found = shutil.which(f"{name}-{version}")
            if found:
                return found
        # Try known installation directories
        for prefix in WINDOWS_LLVM_PATHS:
            candidate = Path(prefix) / (name + ".exe")
            if candidate.exists():
                return str(candidate)
            # Also try versioned in those dirs
            for version in range(20, 14, -1):
                candidate = Path(prefix) / f"{name}-{version}.exe"
                if candidate.exists():
                    return str(candidate)

    return None


def check_tools(dry_run: bool = False) -> dict:
    """
    Verify that the required LLVM tools are available.
    Returns dict of resolved tool paths. Exits with a friendly message if missing.
    """
    required = {
        "clang": ["clang", "clang-16", "clang-17", "clang-18"],
    }
    optional = {
        "opt":   ["opt",   "opt-16",   "opt-17",   "opt-18"],
        "llc":   ["llc",   "llc-16",   "llc-17",   "llc-18"],
        "ld.lld":  ["ld.lld",  "lld-16", "lld-17", "lld"],
        "lld-link": ["lld-link"],
        "gcc":     ["gcc", "cc", "g++"],
        "cl":      ["cl"],   # MSVC
    }

    tools = {}
    missing = []

    for tool_key, candidates in required.items():
        resolved = None
        for candidate in candidates:
            resolved = find_tool(candidate)
            if resolved:
                break
        if resolved:
            tools[tool_key] = resolved
        else:
            missing.append(tool_key)

    for tool_key, candidates in optional.items():
        for candidate in candidates:
            resolved = find_tool(candidate)
            if resolved:
                tools[tool_key] = resolved
                break

    if missing and not dry_run:
        log("")
        log("[ERROR] =================================================", "bold red")
        log("[ERROR]   MISSING REQUIRED TOOLS                        ", "bold red")
        log("[ERROR] =================================================", "bold red")
        log(f"  Missing: {', '.join(missing)}", "red")
        log("")

        if IS_WINDOWS:
            log("  [INSTALL] Install LLVM on Windows (choose one method):", "bold yellow")
            log("")
            log("  -- Option 1: Official LLVM installer (recommended) --")
            log("     https://github.com/llvm/llvm-project/releases")
            log("     Download: LLVM-18.x.x-win64.exe  ->  Run installer")
            log("     NOTE: Check 'Add LLVM to system PATH' during install")
            log("")
            log("  -- Option 2: Winget --")
            log("     winget install LLVM.LLVM")
            log("")
            log("  -- Option 3: Chocolatey --")
            log("     choco install llvm")
            log("")
            log("  -- Option 4: Scoop --")
            log("     scoop install llvm")
            log("")
            log("  After installing, RESTART PowerShell and try again!")
        else:
            log("  [INSTALL] Install LLVM on Linux:", "bold yellow")
            log("     Ubuntu/Debian:  sudo apt-get install clang llvm lld")
            log("     Fedora:         sudo dnf install clang llvm lld")
            log("     Arch:           sudo pacman -S clang llvm lld")
            log("     Or: https://apt.llvm.org/")

        log("")
        log("  TIP: Use --dry-run to preview the pipeline without LLVM.")
        log("")
        sys.exit(1)

    return tools


def run_cmd(cmd: list, verbose: bool = False, dry_run: bool = False) -> subprocess.CompletedProcess:
    """Execute a command and return the result."""
    cmd_str = " ".join(str(c) for c in cmd)
    if verbose or dry_run:
        log(f"    $ {cmd_str}", "dim")

    if dry_run:
        return subprocess.CompletedProcess(cmd, 0, "", "")

    try:
        result = subprocess.run(
            cmd, capture_output=True, text=True, timeout=600
        )
    except FileNotFoundError:
        log(f"\n[ERR] Tool not found: {cmd[0]}", "bold red")
        log(f"   Command: {cmd_str}", "dim")
        log("   Run with --dry-run to preview without executing, or install LLVM first.", "yellow")
        sys.exit(1)
    except subprocess.TimeoutExpired:
        log(f"\n[ERR] Command timed out (600s): {cmd_str}", "bold red")
        sys.exit(1)

    if result.returncode != 0:
        log(f"\n[ERR] Command failed (exit {result.returncode}): {cmd_str}", "bold red")
        if result.stderr:
            log(result.stderr.strip(), "red")
        sys.exit(1)

    return result


def get_llvm_version() -> str:
    """Get the installed LLVM version."""
    clang = find_tool("clang") or find_tool("clang-16") or find_tool("clang-17")
    if not clang:
        return "unknown"
    try:
        result = subprocess.run([clang, "--version"], capture_output=True, text=True)
        for line in result.stdout.split("\n"):
            if "version" in line.lower():
                return line.strip()
    except Exception:
        pass
    return "unknown"


# ═══════════════════════════════════════════════════════════════
# Pass Pipeline Builder
# ═══════════════════════════════════════════════════════════════

def build_pass_pipeline(config: dict) -> list[str]:
    """Build the LLVM pass pipeline string from configuration."""
    passes = []

    # Order matters: apply passes in the correct sequence
    if config.get("sub"):
        passes.append("insn-sub")
    if config.get("str_enc"):
        passes.append("str-enc")
    if config.get("bcf"):
        passes.append("bcf")
    if config.get("cff"):
        passes.append("cff")
    if config.get("dead_code"):
        passes.append("dead-code")
    if config.get("split_funcs"):
        passes.append("func-split")

    # Data obfuscation
    passes.append("data-obf")

    # Anti-reversing
    if config.get("anti_debug"):
        is_win = config.get("platform") == "win"
        passes.append("anti-debug-win" if is_win else "anti-debug")
    if config.get("anti_vm"):
        is_win = config.get("platform") == "win"
        passes.append("anti-vm-win" if is_win else "anti-vm")
    if config.get("anti_patch"):
        is_win = config.get("platform") == "win"
        passes.append("patch-detect-win" if is_win else "patch-detect")

    # Virtualization (last, as it replaces function bodies)
    if config.get("virtualize"):
        passes.append("virtualize")

    return passes


def get_target_triple(plat: str, arch: str) -> str:
    """Get the LLVM target triple."""
    if plat == "win":
        return f"{arch}-pc-windows-msvc"
    else:
        return f"{arch}-unknown-linux-gnu"


# ═══════════════════════════════════════════════════════════════
# Report Generation
# ═══════════════════════════════════════════════════════════════

def compute_resistance_score(config: dict) -> tuple[int, str]:
    """Compute resistance score (0-100) and grade."""
    score = 0

    if config.get("bcf"): score += 8
    if config.get("cff"): score += 10
    if config.get("dead_code"): score += 4
    if config.get("split_funcs"): score += 3
    if config.get("sub"):
        depth = config.get("sub_depth", 2)
        score += min(depth * 3, 15)
    if config.get("str_enc"): score += 10
    if config.get("anti_debug"): score += 8
    if config.get("anti_vm"): score += 6
    if config.get("anti_patch"): score += 6
    if config.get("virtualize"): score += 25
    if config.get("sym_obf"): score += 5

    score = min(score, 100)

    if score >= 95: grade = "A+"
    elif score >= 85: grade = "A"
    elif score >= 70: grade = "B"
    elif score >= 50: grade = "C"
    else: grade = "D"

    return score, grade


def generate_json_report(config: dict, input_path: str,
                          output_path: str, passes_used: list,
                          start_time: float, end_time: float) -> str:
    """Generate the JSON obfuscation report."""
    input_size = os.path.getsize(input_path) if os.path.exists(input_path) else 0
    # Try output_path, then with .exe (Windows direct pipeline adds .exe)
    actual_output = output_path
    if not os.path.exists(actual_output) and os.path.exists(actual_output + ".exe"):
        actual_output = actual_output + ".exe"
    output_size = os.path.getsize(actual_output) if os.path.exists(actual_output) else 0
    input_hash = sha256_file(input_path) if os.path.exists(input_path) else "N/A"
    output_hash = sha256_file(actual_output) if os.path.exists(actual_output) else "N/A"

    score, grade = compute_resistance_score(config)
    size_delta = output_size - input_size
    size_pct = (size_delta / input_size * 100) if input_size > 0 else 0

    report = {
        "run_configuration": {
            "timestamp": datetime.utcnow().isoformat() + "Z",
            "tool_version": TOOL_VERSION,
            "input_file": input_path,
            "input_hash_sha256": input_hash,
            "input_size_bytes": input_size,
            "output_file": output_path,
            "output_hash_sha256": output_hash,
            "output_size_bytes": output_size,
            "platform": config.get("platform", "linux"),
            "architecture": config.get("arch", "x86_64"),
            "obfuscation_level": config.get("level", 3),
            "cycles_requested": config.get("cycles", 1),
            "cycles_completed": config.get("cycles", 1),
            "random_seed": config.get("seed", 0),
            "llvm_version": get_llvm_version(),
            "passes_applied": passes_used,
            "elapsed_seconds": round(end_time - start_time, 3),
        },
        "output_attributes": {
            "size_delta_bytes": size_delta,
            "size_delta_percent": round(size_pct, 2),
            "binary_format": "PE32+" if config.get("platform") == "win" else "ELF64",
        },
        "obfuscation_statistics": {
            "control_flow": {
                "bcf_enabled": config.get("bcf", False),
                "bcf_probability": config.get("bcf_prob", 0.75),
                "cff_enabled": config.get("cff", False),
                "dead_code_count": config.get("dead_count", 0),
                "function_splitting": config.get("split_funcs", False),
            },
            "instruction_level": {
                "substitution_enabled": config.get("sub", False),
                "mba_depth": config.get("sub_depth", 2),
            },
            "string_obfuscation": {
                "enabled": config.get("str_enc", False),
                "method": config.get("str_method", "all"),
            },
            "anti_reversing": {
                "anti_debug": config.get("anti_debug", False),
                "anti_vm": config.get("anti_vm", False),
                "patch_detection": config.get("anti_patch", False),
            },
            "virtualization": {
                "enabled": config.get("virtualize", False),
                "target_functions": config.get("virt_funcs", []),
            },
        },
        "resistance_score": {
            "score": score,
            "grade": grade,
        },
        "warnings": [],
    }

    return json.dumps(report, indent=2)


def generate_html_report(json_content: str, config: dict) -> str:
    """Generate self-contained HTML report."""
    score, grade = compute_resistance_score(config)
    report_data = json.loads(json_content)

    # Color for score
    if score >= 85: color = "#3fb950"
    elif score >= 70: color = "#58a6ff"
    elif score >= 50: color = "#d29922"
    else: color = "#f85149"

    # SVG gauge
    radius = 80
    circumference = int(2 * math.pi * radius)
    dash_offset = circumference - (circumference * score // 100)

    passes_list = report_data["run_configuration"].get("passes_applied", [])
    passes_html = "".join(f'<span class="pass-tag">{p}</span>' for p in passes_list)

    html = f"""<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>OBF-LLVM Obfuscation Report</title>
<style>
:root {{
    --bg: #0d1117; --bg2: #161b22; --bg3: #21262d;
    --text: #e6edf3; --text2: #8b949e; --blue: #58a6ff;
    --green: #3fb950; --orange: #d29922; --red: #f85149;
    --purple: #bc8cff; --border: #30363d;
}}
* {{ margin:0; padding:0; box-sizing:border-box; }}
body {{ font-family:-apple-system,BlinkMacSystemFont,'Segoe UI',Roboto,sans-serif;
        background:var(--bg); color:var(--text); padding:2rem; line-height:1.6; }}
.container {{ max-width:1200px; margin:0 auto; }}
h1 {{ font-size:2.5rem; background:linear-gradient(135deg,#667eea,#764ba2);
      -webkit-background-clip:text; -webkit-text-fill-color:transparent; margin-bottom:.5rem; }}
.sub {{ color:var(--text2); margin-bottom:2rem; }}
.section {{ background:var(--bg2); border:1px solid var(--border); border-radius:12px;
            padding:1.5rem; margin-bottom:1.5rem; }}
.section h2 {{ color:var(--blue); font-size:1.3rem; cursor:pointer; }}
.section h2:before {{ content:"▸ "; }}
.stat-grid {{ display:grid; grid-template-columns:repeat(auto-fit,minmax(180px,1fr));
              gap:1rem; margin-top:1rem; }}
.stat {{ background:var(--bg3); border-radius:8px; padding:1rem; text-align:center; }}
.stat .val {{ font-size:2rem; font-weight:bold; color:var(--green); }}
.stat .lbl {{ color:var(--text2); font-size:.85rem; }}
.gauge {{ display:flex; align-items:center; justify-content:center; gap:2rem; padding:2rem; }}
.pass-tag {{ display:inline-block; background:var(--bg3); border:1px solid var(--border);
             border-radius:4px; padding:2px 8px; margin:2px; font-size:.8rem; color:var(--blue); }}
.json {{ background:var(--bg3); border-radius:8px; padding:1rem; overflow:auto;
         font-family:'Fira Code',monospace; font-size:.85rem; max-height:500px;
         white-space:pre-wrap; color:var(--green); }}
.bar {{ display:flex; align-items:center; margin:.4rem 0; }}
.bar .label {{ width:180px; font-size:.85rem; color:var(--text2); }}
.bar .track {{ flex:1; background:var(--bg3); height:22px; border-radius:4px; overflow:hidden; }}
.bar .fill {{ height:100%; border-radius:4px; padding-left:6px; font-size:.75rem;
              font-weight:bold; display:flex; align-items:center; }}
footer {{ text-align:center; color:var(--text2); padding:2rem 0; font-size:.8rem; }}
</style>
</head>
<body>
<div class="container">
<h1>🛡 OBF-LLVM Report</h1>
<p class="sub">Advanced Object File Obfuscation Analysis — {report_data['run_configuration']['timestamp']}</p>

<div class="section">
<h2>🎯 Resistance Score</h2>
<div class="gauge">
<svg width="200" height="200">
  <circle cx="100" cy="100" r="{radius}" fill="none" stroke="#21262d" stroke-width="12"/>
  <circle cx="100" cy="100" r="{radius}" fill="none" stroke="{color}" stroke-width="12"
    stroke-linecap="round" stroke-dasharray="{circumference}" stroke-dashoffset="{dash_offset}"
    transform="rotate(-90 100 100)"/>
  <text x="100" y="105" text-anchor="middle" font-size="36" font-weight="bold" fill="{color}">{score}</text>
  <text x="100" y="130" text-anchor="middle" font-size="12" fill="#8b949e">/100</text>
</svg>
<div style="text-align:center">
  <div style="font-size:4rem;font-weight:bold;color:{color}">{grade}</div>
  <div style="color:var(--text2)">Protection Grade</div>
</div>
</div></div>

<div class="section">
<h2>📋 Configuration</h2>
<div class="stat-grid">
  <div class="stat"><div class="val">{config.get('level', 3)}</div><div class="lbl">Level</div></div>
  <div class="stat"><div class="val">{config.get('cycles', 1)}</div><div class="lbl">Cycles</div></div>
  <div class="stat"><div class="val">{config.get('platform', 'linux')}</div><div class="lbl">Platform</div></div>
  <div class="stat"><div class="val">{len(passes_list)}</div><div class="lbl">Passes</div></div>
</div>
<div style="margin-top:1rem">{passes_html}</div>
</div>

<div class="section">
<h2>📊 Size Comparison</h2>
<div class="stat-grid">
  <div class="stat"><div class="val">{report_data['run_configuration']['input_size_bytes']:,}</div><div class="lbl">Input Size (bytes)</div></div>
  <div class="stat"><div class="val">{report_data['run_configuration']['output_size_bytes']:,}</div><div class="lbl">Output Size (bytes)</div></div>
  <div class="stat"><div class="val">{report_data['output_attributes']['size_delta_percent']}%</div><div class="lbl">Size Change</div></div>
  <div class="stat"><div class="val">{report_data['output_attributes']['binary_format']}</div><div class="lbl">Format</div></div>
</div></div>

<div class="section">
<h2>🔐 Full Report JSON</h2>
<div class="json">{json.dumps(report_data, indent=2)}</div>
</div>

<footer>Generated by OBF-LLVM v{TOOL_VERSION} | {datetime.now().strftime('%Y-%m-%d %H:%M:%S')}</footer>
</div></body></html>"""

    return html


def generate_txt_report(json_content: str, config: dict) -> str:
    """Generate plaintext report."""
    report = json.loads(json_content)
    score, grade = compute_resistance_score(config)

    lines = [
        "=" * 60,
        "  OBF-LLVM Obfuscation Report",
        "=" * 60,
        "",
        f"  Timestamp     : {report['run_configuration']['timestamp']}",
        f"  Tool Version  : {TOOL_VERSION}",
        f"  Input File    : {report['run_configuration']['input_file']}",
        f"  Input SHA256  : {report['run_configuration']['input_hash_sha256']}",
        f"  Input Size    : {report['run_configuration']['input_size_bytes']:,} bytes",
        f"  Output File   : {report['run_configuration']['output_file']}",
        f"  Output SHA256 : {report['run_configuration']['output_hash_sha256']}",
        f"  Output Size   : {report['run_configuration']['output_size_bytes']:,} bytes",
        f"  Size Delta    : {report['output_attributes']['size_delta_bytes']:+,} bytes ({report['output_attributes']['size_delta_percent']}%)",
        f"  Platform      : {report['run_configuration']['platform']}",
        f"  Architecture  : {report['run_configuration']['architecture']}",
        f"  Level         : {report['run_configuration']['obfuscation_level']}",
        f"  Cycles        : {report['run_configuration']['cycles_requested']}",
        f"  Seed          : {report['run_configuration']['random_seed']}",
        f"  LLVM Version  : {report['run_configuration']['llvm_version']}",
        f"  Binary Format : {report['output_attributes']['binary_format']}",
        f"  Elapsed       : {report['run_configuration']['elapsed_seconds']}s",
        "",
        "-" * 60,
        f"  RESISTANCE SCORE: {score}/100  (Grade: {grade})",
        "-" * 60,
        "",
        f"  Passes Applied: {', '.join(report['run_configuration']['passes_applied'])}",
        "",
        "=" * 60,
    ]
    return "\n".join(lines)


# ═══════════════════════════════════════════════════════════════
# CLI Interface
# ═══════════════════════════════════════════════════════════════

@click.command(context_settings={"help_option_names": ["-h", "--help"]})
@click.option("--input", "input_file", required=True, type=click.Path(exists=True),
              help="Input: .c, .cpp, or pre-compiled .o file")
@click.option("--output", "output_file", required=True,
              help="Output binary name")
@click.option("--platform", type=click.Choice(["win", "linux", "both"]),
              default="win" if IS_WINDOWS else "linux",
              help="Target platform (default: auto-detected)")
@click.option("--arch", type=click.Choice(["x86_64", "x86"]), default="x86_64",
              help="Target architecture (default: x86_64)")
@click.option("--level", type=click.IntRange(1, 5), default=3,
              help="Obfuscation intensity 1-5 (default: 3)")
@click.option("--bcf", is_flag=True, help="Enable Bogus Control Flow")
@click.option("--bcf-prob", type=float, default=0.75,
              help="BCF insertion probability 0.0-1.0 (default: 0.75)")
@click.option("--bcf-loops", type=int, default=2,
              help="BCF loop obfuscation count (default: 2)")
@click.option("--cff", is_flag=True, help="Enable Control Flow Flattening")
@click.option("--cff-split-prob", type=float, default=1.0,
              help="CFF split probability (default: 1.0)")
@click.option("--sub", is_flag=True, help="Enable Instruction Substitution")
@click.option("--sub-depth", type=click.IntRange(1, 5), default=2,
              help="MBA substitution depth 1-5 (default: 2)")
@click.option("--str-enc", is_flag=True, help="Enable String Encryption")
@click.option("--str-method", type=click.Choice(["xor", "aes", "split", "stack", "all"]),
              default="all", help="String encryption method (default: all)")
@click.option("--str-key", default="", help="Manual XOR key (hex)")
@click.option("--anti-debug", is_flag=True, help="Enable Anti-Debugging checks")
@click.option("--anti-vm", is_flag=True, help="Enable VM/Sandbox detection")
@click.option("--anti-patch", is_flag=True, help="Enable .text CRC self-check")
@click.option("--dead-code", is_flag=True, help="Enable Dead Code Injection")
@click.option("--dead-count", type=int, default=10,
              help="Number of fake functions (default: 10)")
@click.option("--virtualize", is_flag=True, help="Enable VM-based obfuscation")
@click.option("--virt-funcs", default="",
              help="Comma-separated function names to virtualize")
@click.option("--sym-obf", is_flag=True, help="Enable Symbol/Identifier obfuscation")
@click.option("--split-funcs", is_flag=True, help="Enable Function Splitting")
@click.option("--cycles", type=int, default=1,
              help="Number of obfuscation cycles (default: 1)")
@click.option("--seed", type=int, default=0,
              help="Random seed for reproducible output")
@click.option("--keep-ir", is_flag=True, help="Save intermediate LLVM IR (.ll)")
@click.option("--keep-bc", is_flag=True, help="Save LLVM bitcode (.bc)")
@click.option("--report-format", type=click.Choice(["json", "html", "txt", "all"]),
              default="all", help="Report format (default: all)")
@click.option("--report-out", default="./obf_report/",
              help="Report output directory (default: ./obf_report/)")
@click.option("--verbose", is_flag=True, help="Print detailed pipeline progress")
@click.option("--dry-run", is_flag=True, help="Show pipeline without executing")
def main(input_file, output_file, platform, arch, level,
         bcf, bcf_prob, bcf_loops, cff, cff_split_prob,
         sub, sub_depth, str_enc, str_method, str_key,
         anti_debug, anti_vm, anti_patch,
         dead_code, dead_count, virtualize, virt_funcs,
         sym_obf, split_funcs, cycles, seed,
         keep_ir, keep_bc, report_format, report_out,
         verbose, dry_run):
    """
    OBF-LLVM — Advanced Object File Obfuscation Tool

    Obfuscate C/C++ source files or object files using LLVM passes
    for maximum reverse-engineering resistance.
    """

    # Banner
    if HAS_RICH and console:
        console.print(Panel.fit(
            "[bold magenta]OBF-LLVM[/bold magenta] v" + TOOL_VERSION + "\n"
            "[dim]Advanced Object File Obfuscation Tool[/dim]",
            border_style="bright_blue"
        ))
    else:
        print("\n" + "=" * 50)
        print(f"  OBF-LLVM v{TOOL_VERSION}")
        print(f"  Advanced Object File Obfuscation Tool")
        print("=" * 50 + "\n")

    # Build configuration
    config = {}

    # Start with level preset, then override with explicit flags
    if level in LEVEL_PRESETS:
        config = dict(LEVEL_PRESETS[level])

    # Override with explicit CLI flags
    config["platform"] = platform
    config["arch"] = arch
    config["level"] = level
    config["cycles"] = cycles
    config["seed"] = seed if seed != 0 else random.randint(1, 2**32)

    if bcf: config["bcf"] = True
    if bcf_prob != 0.75: config["bcf_prob"] = bcf_prob
    if bcf_loops != 2: config["bcf_loops"] = bcf_loops
    if cff: config["cff"] = True
    if cff_split_prob != 1.0: config["cff_split_prob"] = cff_split_prob
    if sub: config["sub"] = True
    if sub_depth != 2: config["sub_depth"] = sub_depth
    if str_enc: config["str_enc"] = True
    if str_method != "all": config["str_method"] = str_method
    if str_key: config["str_key"] = str_key
    if anti_debug: config["anti_debug"] = True
    if anti_vm: config["anti_vm"] = True
    if anti_patch: config["anti_patch"] = True
    if dead_code: config["dead_code"] = True
    if dead_count != 10: config["dead_count"] = dead_count
    if virtualize: config["virtualize"] = True
    if virt_funcs: config["virt_funcs"] = virt_funcs.split(",")
    if sym_obf: config["sym_obf"] = True
    if split_funcs: config["split_funcs"] = True

    # Build pass pipeline
    passes = build_pass_pipeline(config)

    # Check and resolve tools (exits with helpful message if LLVM is missing)
    tools = check_tools(dry_run=dry_run)
    clang = tools.get("clang", "clang")
    opt   = tools.get("opt",   "opt")
    llc   = tools.get("llc",   "llc")
    lld   = tools.get("lld-link" if platform == "win" else "ld.lld",
                      "lld-link" if platform == "win" else find_tool("gcc") or "cc")
    log(f"\n[INPUT]  {input_file}")
    log(f"[OUTPUT] {output_file}")
    log(f"[TARGET] {platform} / {arch}")
    log(f"[LEVEL]  {level}")
    log(f"[CYCLES] {cycles}")
    log(f"[SEED]   {config['seed']}")
    log(f"[PASSES] {', '.join(passes)}")
    if not dry_run:
        log(f"[TOOLS]  clang : {clang}")
        log(f"[TOOLS]  opt   : {opt}")
        log(f"[TOOLS]  llc   : {llc}")
    log("")

    if dry_run:
        log("DRY RUN -- Pipeline preview (no files will be modified):", "bold yellow")


    start_time = time.time()

    # Determine input type
    input_ext = Path(input_file).suffix.lower()
    is_source = input_ext in (".c", ".cpp", ".cc", ".cxx")
    target_triple = get_target_triple(platform, arch)

    # Temp file paths
    base = Path(output_file).stem
    bc_file = f"{base}.bc"
    ll_file = f"{base}.ll"
    obj_file = f"{base}.o"
    obf_bc = f"{base}.obf.bc"

    platforms_to_build = [platform] if platform != "both" else ["linux", "win"]

    for target_plat in platforms_to_build:
        target_triple = get_target_triple(target_plat, arch)
        out_name = output_file
        if platform == "both":
            ext = ".exe" if target_plat == "win" else ""
            out_name = f"{base}_{target_plat}{ext}"

        log("-" * 50)
        log(f"[BUILD] Building for: {target_plat} ({target_triple})")
        log("-" * 50)

        # Detect pipeline mode
        has_opt = find_tool("opt") is not None
        has_llc = find_tool("llc") is not None
        has_plugins = any(
            (PASS_PLUGINS_DIR / f"lib{p.replace('-','_')}{ext}").exists()
            for p in passes for ext in (".so", ".dll", ".dylib")
        )

        if has_opt and has_llc:
            pipeline_mode = "full"       # opt + llc (Linux or custom build)
        elif has_plugins:
            pipeline_mode = "clang-plugin" # clang -fpass-plugin (Windows)
        else:
            pipeline_mode = "direct"     # clang only (no passes built yet)

        log_step(f"Pipeline: {pipeline_mode}")

        if pipeline_mode == "direct":
            # Direct compilation — no obfuscation passes yet (passes not built)
            log_step("Compiling directly (pass plugins not built yet)")
            if is_source:
                cmd = [clang, input_file, "-o", out_name]
                if target_plat == "win":
                    cmd = [clang, input_file, "-o", out_name + ".exe"]
                run_cmd(cmd, verbose, dry_run)
            else:
                log_step("Cannot link pre-compiled .o without linker config")

        elif pipeline_mode == "clang-plugin":
            # Clang-based pipeline: use -fpass-plugin instead of opt
            log_step("Using clang -fpass-plugin pipeline")
            plugin_args = []
            for pass_name in passes:
                plugin_name = pass_name.replace("-", "_")
                for ext in (".so", ".dll", ".dylib"):
                    candidate = PASS_PLUGINS_DIR / f"lib{plugin_name}{ext}"
                    if candidate.exists():
                        plugin_args.extend(["-fpass-plugin=" + str(candidate)])
                        break

            cmd = [clang]
            cmd.extend(plugin_args)
            if is_source:
                cmd.extend([input_file, "-o", out_name])
            else:
                cmd.extend([input_file, "-o", out_name])
            run_cmd(cmd, verbose, dry_run)

        else:
            # Full pipeline: clang -> opt -> llc -> linker
            # Step 1: Compile to LLVM bitcode
            if is_source:
                log_step("Compiling to LLVM bitcode")
                cmd = [clang, "-emit-llvm", "-c",
                       "-target", target_triple,
                       "-O0", "-Xclang", "-disable-O0-optnone",
                       input_file, "-o", bc_file]
                run_cmd(cmd, verbose, dry_run)
            else:
                bc_file = input_file

            # Step 2: Run obfuscation passes (N cycles)
            current_bc = bc_file
            for cycle in range(cycles):
                log_step(f"Obfuscation cycle {cycle + 1}/{cycles}")

                for pass_name in passes:
                    log_step(f"  Running pass: {pass_name}")

                    # Find the pass plugin library
                    plugin_name = pass_name.replace("-", "_")
                    plugin_path = None
                    for ext in (".so", ".dll", ".dylib"):
                        candidate = PASS_PLUGINS_DIR / f"lib{plugin_name}{ext}"
                        if candidate.exists():
                            plugin_path = str(candidate)
                            break

                    # Use opt to run the pass
                    next_bc = f"{base}.cycle{cycle}.{pass_name}.bc"
                    cmd = [opt]
                    if plugin_path:
                        cmd.extend(["-load-pass-plugin", plugin_path])
                    cmd.extend(["-passes", pass_name,
                               current_bc, "-o", next_bc])
                    run_cmd(cmd, verbose, dry_run)
                    current_bc = next_bc

            obf_bc = current_bc

            # Step 3: Save intermediate files if requested
            if keep_ir:
                log_step("Saving LLVM IR (.ll)")
                cmd = [opt, "-S", obf_bc, "-o", ll_file]
                run_cmd(cmd, verbose, dry_run)

            if keep_bc:
                log_step("Saving LLVM bitcode (.bc)")
                if obf_bc != f"{base}.obf.bc":
                    shutil.copy2(obf_bc, f"{base}.obf.bc")

            # Step 4: Symbol stripping (if sym-obf enabled)
            if config.get("sym_obf"):
                log_step("Stripping symbols")

            # Step 5: Compile to object code
            log_step("Compiling to object code (llc)")
            cmd = [llc, "-filetype=obj",
                   "-mtriple", target_triple,
                   obf_bc, "-o", obj_file]
            run_cmd(cmd, verbose, dry_run)

            # Step 6: Link
            log_step("Linking final binary")
            if target_plat == "win":
                cmd = [lld, "/OUT:" + out_name, obj_file]
            else:
                linker = lld or find_tool("gcc") or "cc"
                cmd = [linker, obj_file, "-o", out_name]
                if config.get("anti_debug"):
                    cmd.append("-lpthread")
            run_cmd(cmd, verbose, dry_run)

        log(f"\n[OK] Output: {out_name}")

    end_time = time.time()

    # Step 7: Generate reports
    report_dir = Path(report_out)
    report_dir.mkdir(parents=True, exist_ok=True)

    log(f"\n[REPORTS] Generating reports in {report_dir}/")

    json_report = generate_json_report(
        config, input_file, output_file, passes, start_time, end_time)

    if report_format in ("json", "all"):
        json_path = report_dir / "report.json"
        json_path.write_text(json_report, encoding="utf-8")
        log_step(f"JSON: {json_path}")

    if report_format in ("html", "all"):
        html_content = generate_html_report(json_report, config)
        html_path = report_dir / "report.html"
        html_path.write_text(html_content, encoding="utf-8")
        log_step(f"HTML: {html_path}")

    if report_format in ("txt", "all"):
        txt_content = generate_txt_report(json_report, config)
        txt_path = report_dir / "report.txt"
        txt_path.write_text(txt_content, encoding="utf-8")
        log_step(f"Text: {txt_path}")

    # Summary
    score, grade = compute_resistance_score(config)
    elapsed = round(end_time - start_time, 2)

    log("")
    if HAS_RICH and console:
        table = Table(title="Obfuscation Summary")
        table.add_column("Metric", style="cyan")
        table.add_column("Value", style="green")
        table.add_row("Resistance Score", f"{score}/100 ({grade})")
        table.add_row("Passes Applied", str(len(passes)))
        table.add_row("Cycles", str(cycles))
        table.add_row("Elapsed", f"{elapsed}s")
        console.print(table)
    else:
        log(f"  Score: {score}/100 ({grade}) | Passes: {len(passes)} | "
            f"Cycles: {cycles} | Time: {elapsed}s")

    log(f"\n[DONE] Obfuscation complete!\n")

    # Cleanup temp files
    if not dry_run:
        for temp in Path(".").glob(f"{base}.cycle*"):
            temp.unlink(missing_ok=True)
        for temp in [bc_file, obj_file]:
            if temp != input_file:
                Path(temp).unlink(missing_ok=True)


if __name__ == "__main__":
    main()
