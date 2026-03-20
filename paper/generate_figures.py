#!/usr/bin/env python3
"""
generate_figures.py — Generate all research paper diagrams as PDF files.
OBF-LLVM: Advanced Object File Obfuscation Using LLVM Compiler Infrastructure
"""
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
import matplotlib.patches as mpatches
from matplotlib.patches import FancyBboxPatch, FancyArrowPatch
import numpy as np
import os

OUT_DIR = os.path.join(os.path.dirname(__file__), "figures")
os.makedirs(OUT_DIR, exist_ok=True)

# Color palette
C_PRIMARY = '#1a73e8'
C_SECONDARY = '#34a853'
C_ACCENT = '#ea4335'
C_WARN = '#fbbc04'
C_DARK = '#202124'
C_LIGHT = '#f8f9fa'
C_BLUE_L = '#d2e3fc'
C_GREEN_L = '#ceead6'
C_RED_L = '#fce8e6'
C_ORANGE_L = '#fef7e0'
C_PURPLE = '#9334e6'
C_PURPLE_L = '#e8d0f8'
C_TEAL = '#00897b'
C_TEAL_L = '#d0f0ed'

def save(fig, name):
    path = os.path.join(OUT_DIR, f"{name}.pdf")
    fig.savefig(path, format='pdf', bbox_inches='tight', dpi=300)
    plt.close(fig)
    print(f"  [OK] {path}")


# ═══════════════════════════════════════════════════════════════
# Figure 1: System Architecture Overview
# ═══════════════════════════════════════════════════════════════
def fig_system_architecture():
    fig, ax = plt.subplots(figsize=(10, 7))
    ax.set_xlim(0, 10)
    ax.set_ylim(0, 7)
    ax.axis('off')
    ax.set_title('OBF-LLVM System Architecture', fontsize=14, fontweight='bold', pad=15)

    def box(x, y, w, h, text, color, fc):
        rect = FancyBboxPatch((x, y), w, h, boxstyle="round,pad=0.1",
                              facecolor=fc, edgecolor=color, linewidth=2)
        ax.add_patch(rect)
        ax.text(x + w/2, y + h/2, text, ha='center', va='center',
                fontsize=9, fontweight='bold', color=C_DARK, wrap=True)

    def arrow(x1, y1, x2, y2):
        ax.annotate('', xy=(x2, y2), xytext=(x1, y1),
                    arrowprops=dict(arrowstyle='->', color=C_DARK, lw=1.5))

    # Input layer
    box(0.3, 6.0, 2.0, 0.7, 'C/C++ Source\nFiles', C_PRIMARY, C_BLUE_L)
    box(2.8, 6.0, 2.0, 0.7, 'Pre-compiled\nObject Files', C_PRIMARY, C_BLUE_L)

    # CLI Orchestrator
    box(1.5, 4.8, 3.5, 0.7, 'Python CLI Orchestrator\n(obfllvm.py)', C_PURPLE, C_PURPLE_L)

    # LLVM Frontend
    box(0.5, 3.5, 2.0, 0.7, 'Clang Frontend\n(LLVM IR)', C_TEAL, C_TEAL_L)

    # Pass Pipeline (center)
    box(3.0, 2.5, 4.5, 2.0, '', C_PRIMARY, '#eef3ff')
    ax.text(5.25, 4.3, 'LLVM Pass Pipeline', ha='center', va='center',
            fontsize=10, fontweight='bold', color=C_PRIMARY)

    # Individual passes inside pipeline
    passes = [
        ('Instruction\nSubstitution', 3.2, 3.6),
        ('String\nEncryption', 5.3, 3.6),
        ('Bogus\nControl Flow', 3.2, 2.7),
        ('Control Flow\nFlattening', 5.3, 2.7),
    ]
    for text, px, py in passes:
        box(px, py, 1.8, 0.7, text, C_SECONDARY, C_GREEN_L)

    # Right side passes
    box(8.0, 4.0, 1.7, 0.7, 'Anti-Debug\nAnti-VM', C_ACCENT, C_RED_L)
    box(8.0, 3.0, 1.7, 0.7, 'Patch Detect\nCRC Check', C_ACCENT, C_RED_L)
    box(8.0, 2.0, 1.7, 0.7, 'MicroVM\nVirtualizer', C_WARN, C_ORANGE_L)

    # Backend
    box(3.0, 1.0, 2.0, 0.7, 'LLVM Backend\n(LLC/Clang)', C_TEAL, C_TEAL_L)

    # Output
    box(6.0, 1.0, 2.0, 0.7, 'Obfuscated\nBinary (PE/ELF)', C_ACCENT, C_RED_L)

    # Reporter
    box(6.0, 0.0, 2.5, 0.7, 'Report Generator\n(JSON/HTML/TXT)', C_PURPLE, C_PURPLE_L)

    # Arrows
    arrow(1.3, 6.0, 2.5, 5.5)
    arrow(3.8, 6.0, 3.5, 5.5)
    arrow(3.25, 4.8, 1.5, 4.2)
    arrow(3.25, 4.8, 5.0, 4.5)
    arrow(1.5, 3.5, 3.5, 3.5)
    arrow(7.5, 3.5, 8.0, 3.5)
    arrow(5.25, 2.5, 4.0, 1.7)
    arrow(5.0, 1.4, 6.0, 1.4)
    arrow(7.0, 1.0, 7.0, 0.7)

    save(fig, 'fig1_system_architecture')


# ═══════════════════════════════════════════════════════════════
# Figure 2: Obfuscation Pipeline Flow
# ═══════════════════════════════════════════════════════════════
def fig_pipeline_flow():
    fig, ax = plt.subplots(figsize=(12, 3.5))
    ax.set_xlim(0, 12)
    ax.set_ylim(0, 3.5)
    ax.axis('off')
    ax.set_title('OBF-LLVM Obfuscation Pipeline', fontsize=13, fontweight='bold', pad=10)

    stages = [
        ('Source\nCode', 0.2, C_BLUE_L, C_PRIMARY),
        ('LLVM\nBitcode', 1.8, C_TEAL_L, C_TEAL),
        ('Insn\nSubst', 3.4, C_GREEN_L, C_SECONDARY),
        ('String\nEncrypt', 4.8, C_GREEN_L, C_SECONDARY),
        ('BCF +\nCFF', 6.2, C_GREEN_L, C_SECONDARY),
        ('Anti-\nDebug', 7.6, C_RED_L, C_ACCENT),
        ('VM\nLifter', 9.0, C_ORANGE_L, C_WARN),
        ('Object\nCode', 10.4, C_TEAL_L, C_TEAL),
        ('Binary\nOutput', 11.6, C_RED_L, C_ACCENT),
    ]

    for text, x, fc, ec in stages:
        rect = FancyBboxPatch((x, 1.0), 1.2, 1.2, boxstyle="round,pad=0.08",
                              facecolor=fc, edgecolor=ec, linewidth=2)
        ax.add_patch(rect)
        ax.text(x + 0.6, 1.6, text, ha='center', va='center',
                fontsize=8, fontweight='bold', color=C_DARK)

    # Arrows between stages
    for i in range(len(stages) - 1):
        x1 = stages[i][1] + 1.2
        x2 = stages[i+1][1]
        ax.annotate('', xy=(x2, 1.6), xytext=(x1, 1.6),
                    arrowprops=dict(arrowstyle='->', color=C_DARK, lw=1.5))

    # Labels
    ax.text(2.6, 0.5, 'clang -emit-llvm', ha='center', fontsize=7,
            style='italic', color=C_TEAL)
    ax.text(6.2, 0.5, 'opt -passes <pass>', ha='center', fontsize=7,
            style='italic', color=C_SECONDARY)
    ax.text(10.4, 0.5, 'llc / lld-link', ha='center', fontsize=7,
            style='italic', color=C_TEAL)

    # Multi-cycle bracket
    ax.annotate('', xy=(3.4, 2.6), xytext=(9.0 + 1.2, 2.6),
                arrowprops=dict(arrowstyle='<->', color=C_PURPLE, lw=1.5))
    ax.text(6.5, 2.8, 'N Obfuscation Cycles', ha='center', fontsize=9,
            fontweight='bold', color=C_PURPLE)

    save(fig, 'fig2_pipeline_flow')


# ═══════════════════════════════════════════════════════════════
# Figure 3: Control Flow Flattening (Before/After)
# ═══════════════════════════════════════════════════════════════
def fig_cff_transformation():
    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(10, 5))

    for ax in (ax1, ax2):
        ax.set_xlim(0, 5)
        ax.set_ylim(0, 6)
        ax.axis('off')

    ax1.set_title('(a) Original Control Flow', fontsize=11, fontweight='bold')
    ax2.set_title('(b) Flattened Control Flow', fontsize=11, fontweight='bold')

    def block(ax, x, y, w, h, text, color):
        rect = FancyBboxPatch((x, y), w, h, boxstyle="round,pad=0.05",
                              facecolor=color, edgecolor=C_DARK, linewidth=1.5)
        ax.add_patch(rect)
        ax.text(x + w/2, y + h/2, text, ha='center', va='center',
                fontsize=8, fontweight='bold')

    def arr(ax, x1, y1, x2, y2, label=''):
        ax.annotate('', xy=(x2, y2), xytext=(x1, y1),
                    arrowprops=dict(arrowstyle='->', color=C_DARK, lw=1.2))
        if label:
            mx, my = (x1+x2)/2, (y1+y2)/2
            ax.text(mx+0.15, my, label, fontsize=7, color=C_PRIMARY)

    # Original CFG
    block(ax1, 1.5, 5.2, 2, 0.5, 'Entry', C_BLUE_L)
    block(ax1, 0.3, 4.0, 1.8, 0.5, 'if (cond)', C_ORANGE_L)
    block(ax1, 2.9, 4.0, 1.8, 0.5, 'Block B', C_GREEN_L)
    block(ax1, 0.3, 2.8, 1.8, 0.5, 'Block C', C_GREEN_L)
    block(ax1, 2.9, 2.8, 1.8, 0.5, 'Block D', C_GREEN_L)
    block(ax1, 1.5, 1.5, 2, 0.5, 'Exit', C_RED_L)

    arr(ax1, 2.5, 5.2, 1.2, 4.5, 'T')
    arr(ax1, 2.5, 5.2, 3.8, 4.5, 'F')
    arr(ax1, 1.2, 4.0, 1.2, 3.3)
    arr(ax1, 3.8, 4.0, 3.8, 3.3)
    arr(ax1, 1.2, 2.8, 2.0, 2.0)
    arr(ax1, 3.8, 2.8, 3.0, 2.0)

    # Flattened CFG
    block(ax2, 1.5, 5.2, 2, 0.5, 'Entry\nstate=0', C_BLUE_L)
    block(ax2, 1.0, 4.0, 3.0, 0.6, 'while(true)\nswitch(state)', C_PURPLE_L)
    block(ax2, 0.0, 2.8, 1.0, 0.5, 'case 0\nBlock A', C_GREEN_L)
    block(ax2, 1.2, 2.8, 1.0, 0.5, 'case 1\nBlock B', C_GREEN_L)
    block(ax2, 2.4, 2.8, 1.0, 0.5, 'case 2\nBlock C', C_GREEN_L)
    block(ax2, 3.6, 2.8, 1.0, 0.5, 'case 3\nBlock D', C_GREEN_L)
    block(ax2, 1.5, 1.5, 2, 0.5, 'Exit\nstate=-1', C_RED_L)

    arr(ax2, 2.5, 5.2, 2.5, 4.6)
    arr(ax2, 1.5, 4.0, 0.5, 3.3)
    arr(ax2, 2.0, 4.0, 1.7, 3.3)
    arr(ax2, 3.0, 4.0, 2.9, 3.3)
    arr(ax2, 3.5, 4.0, 4.1, 3.3)

    for x in [0.5, 1.7, 2.9, 4.1]:
        ax2.annotate('', xy=(2.5, 4.0), xytext=(x, 2.8),
                    arrowprops=dict(arrowstyle='->', color=C_ACCENT,
                                   lw=0.8, linestyle='dashed'))

    arr(ax2, 2.5, 4.0, 2.5, 2.0)

    fig.suptitle('Fig. 3: Control Flow Flattening Transformation', fontsize=12,
                 fontweight='bold', y=0.02)
    save(fig, 'fig3_cff_transformation')


# ═══════════════════════════════════════════════════════════════
# Figure 4: Bogus Control Flow Insertion
# ═══════════════════════════════════════════════════════════════
def fig_bcf_insertion():
    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(10, 4.5))

    for ax in (ax1, ax2):
        ax.set_xlim(0, 5)
        ax.set_ylim(0, 5.5)
        ax.axis('off')

    ax1.set_title('(a) Original Block', fontsize=11, fontweight='bold')
    ax2.set_title('(b) With Bogus Control Flow', fontsize=11, fontweight='bold')

    def block(ax, x, y, w, h, text, color):
        rect = FancyBboxPatch((x, y), w, h, boxstyle="round,pad=0.05",
                              facecolor=color, edgecolor=C_DARK, linewidth=1.5)
        ax.add_patch(rect)
        ax.text(x + w/2, y + h/2, text, ha='center', va='center',
                fontsize=8, fontweight='bold')

    def arr(ax, x1, y1, x2, y2, label='', color=C_DARK, style='-'):
        ax.annotate('', xy=(x2, y2), xytext=(x1, y1),
                    arrowprops=dict(arrowstyle='->', color=color, lw=1.2,
                                   linestyle=style))
        if label:
            mx, my = (x1+x2)/2 + 0.15, (y1+y2)/2
            ax.text(mx, my, label, fontsize=7, color=color)

    # Original
    block(ax1, 1.5, 4.2, 2, 0.6, 'Predecessor', C_BLUE_L)
    block(ax1, 1.5, 2.5, 2, 0.8, 'Original\nBasic Block', C_GREEN_L)
    block(ax1, 1.5, 1.0, 2, 0.6, 'Successor', C_BLUE_L)
    arr(ax1, 2.5, 4.2, 2.5, 3.3)
    arr(ax1, 2.5, 2.5, 2.5, 1.6)

    # BCF
    block(ax2, 1.5, 4.5, 2, 0.5, 'Predecessor', C_BLUE_L)
    block(ax2, 0.8, 3.3, 2.5, 0.6, 'Opaque Predicate\n(x*x >= 0)', C_ORANGE_L)
    block(ax2, 0.0, 1.8, 2.0, 0.7, 'Original\nBlock', C_GREEN_L)
    block(ax2, 2.8, 1.8, 2.0, 0.7, 'Bogus Clone\n(junk code)', C_RED_L)
    block(ax2, 1.5, 0.5, 2, 0.5, 'Successor', C_BLUE_L)

    arr(ax2, 2.5, 4.5, 2.0, 3.9)
    arr(ax2, 1.3, 3.3, 1.0, 2.5, 'always\ntrue', C_SECONDARY)
    arr(ax2, 2.8, 3.3, 3.8, 2.5, 'never\ntaken', C_ACCENT, '--')
    arr(ax2, 1.0, 1.8, 2.0, 1.0)
    arr(ax2, 3.8, 1.8, 3.0, 1.0, '', C_ACCENT, '--')

    fig.suptitle('Fig. 4: Bogus Control Flow Insertion with Opaque Predicates',
                 fontsize=12, fontweight='bold', y=0.02)
    save(fig, 'fig4_bcf_insertion')


# ═══════════════════════════════════════════════════════════════
# Figure 5: String Encryption Process
# ═══════════════════════════════════════════════════════════════
def fig_string_encryption():
    fig, ax = plt.subplots(figsize=(10, 4))
    ax.set_xlim(0, 10)
    ax.set_ylim(0, 4)
    ax.axis('off')
    ax.set_title('String Encryption and Runtime Decryption', fontsize=13, fontweight='bold', pad=10)

    def box(x, y, w, h, text, fc, ec):
        rect = FancyBboxPatch((x, y), w, h, boxstyle="round,pad=0.06",
                              facecolor=fc, edgecolor=ec, linewidth=1.8)
        ax.add_patch(rect)
        ax.text(x + w/2, y + h/2, text, ha='center', va='center',
                fontsize=8, fontweight='bold', color=C_DARK)

    def arr(x1, y1, x2, y2, label=''):
        ax.annotate('', xy=(x2, y2), xytext=(x1, y1),
                    arrowprops=dict(arrowstyle='->', color=C_DARK, lw=1.5))
        if label:
            mx = (x1 + x2) / 2
            my = (y1 + y2) / 2 + 0.15
            ax.text(mx, my, label, ha='center', fontsize=7,
                    style='italic', color=C_PRIMARY)

    # Compile time (top)
    ax.text(2.5, 3.6, 'Compile Time', fontsize=10, fontweight='bold',
            color=C_ACCENT, ha='center')
    box(0.2, 2.5, 1.8, 0.7, '"API_KEY=..."', C_BLUE_L, C_PRIMARY)
    box(2.5, 2.5, 1.8, 0.7, 'Select Method\nXOR/AES/Split', C_ORANGE_L, C_WARN)
    box(5.0, 2.5, 2.0, 0.7, 'Encrypted Blob\n+ Key in .rodata', C_RED_L, C_ACCENT)

    arr(2.0, 2.85, 2.5, 2.85, '')
    arr(4.3, 2.85, 5.0, 2.85, 'encrypt')

    # Runtime (bottom)
    ax.text(7.5, 3.6, 'Runtime', fontsize=10, fontweight='bold',
            color=C_SECONDARY, ha='center')
    box(5.0, 1.0, 2.0, 0.7, 'Load Encrypted\nBlob from .rodata', C_RED_L, C_ACCENT)
    box(7.5, 1.0, 2.0, 0.7, 'Decrypt Stub\n(auto-generated)', C_GREEN_L, C_SECONDARY)

    arr(5.0, 2.5, 5.5, 1.7, 'embed')
    arr(7.0, 1.35, 7.5, 1.35, '')

    # Output
    box(7.5, 2.5, 2.0, 0.7, 'Original String\n(in memory only)', C_GREEN_L, C_SECONDARY)
    arr(8.5, 1.7, 8.5, 2.5, 'decrypt')

    # Methods list
    ax.text(0.3, 1.5, 'Methods:', fontsize=8, fontweight='bold', color=C_DARK)
    methods = ['XOR (single/multi-byte)', 'AES-128-ECB', 'String Splitting',
               'Stack Construction']
    for i, m in enumerate(methods):
        ax.text(0.3, 1.2 - i*0.25, f'  {i+1}. {m}', fontsize=7, color=C_DARK)

    save(fig, 'fig5_string_encryption')


# ═══════════════════════════════════════════════════════════════
# Figure 6: MicroVM Virtualization Architecture
# ═══════════════════════════════════════════════════════════════
def fig_microvm_architecture():
    fig, ax = plt.subplots(figsize=(10, 6))
    ax.set_xlim(0, 10)
    ax.set_ylim(0, 6)
    ax.axis('off')
    ax.set_title('MicroVM-Based Code Virtualization', fontsize=13, fontweight='bold', pad=10)

    def box(x, y, w, h, text, fc, ec):
        rect = FancyBboxPatch((x, y), w, h, boxstyle="round,pad=0.05",
                              facecolor=fc, edgecolor=ec, linewidth=1.8)
        ax.add_patch(rect)
        ax.text(x + w/2, y + h/2, text, ha='center', va='center',
                fontsize=8, fontweight='bold', color=C_DARK)

    def arr(x1, y1, x2, y2, label=''):
        ax.annotate('', xy=(x2, y2), xytext=(x1, y1),
                    arrowprops=dict(arrowstyle='->', color=C_DARK, lw=1.3))
        if label:
            mx, my = (x1+x2)/2, (y1+y2)/2 + 0.15
            ax.text(mx, my, label, ha='center', fontsize=7, color=C_PRIMARY,
                    style='italic')

    # Original function
    box(0.3, 4.5, 2.0, 0.8, 'Original\nLLVM IR Function', C_BLUE_L, C_PRIMARY)

    # Lifter
    box(3.0, 4.5, 2.0, 0.8, 'IR-to-Bytecode\nLifter', C_ORANGE_L, C_WARN)
    arr(2.3, 4.9, 3.0, 4.9, 'lift')

    # Bytecode
    box(6.0, 4.5, 2.5, 0.8, 'MicroVM Bytecode\n(embedded in .rodata)', C_RED_L, C_ACCENT)
    arr(5.0, 4.9, 6.0, 4.9, 'encode')

    # Replacement stub
    box(0.3, 3.0, 2.0, 0.8, 'Replacement Stub\n(calls interpreter)', C_GREEN_L, C_SECONDARY)
    arr(1.3, 4.5, 1.3, 3.8, 'replace')

    # VM Interpreter (center)
    box(3.0, 1.5, 4.5, 2.3, '', '#f0f0ff', C_PURPLE)
    ax.text(5.25, 3.55, 'MicroVM Interpreter', ha='center',
            fontsize=10, fontweight='bold', color=C_PURPLE)

    # VM components
    box(3.2, 2.7, 1.5, 0.5, 'Fetch &\nDecode', C_PURPLE_L, C_PURPLE)
    box(5.0, 2.7, 1.5, 0.5, 'Execute\nOpcode', C_PURPLE_L, C_PURPLE)
    box(3.2, 1.7, 1.5, 0.5, 'Register\nFile (16)', C_TEAL_L, C_TEAL)
    box(5.0, 1.7, 1.5, 0.5, 'Operand\nStack', C_TEAL_L, C_TEAL)
    box(6.7, 1.7, 0.6, 0.5, 'PC', C_ORANGE_L, C_WARN)

    arr(4.7, 2.95, 5.0, 2.95)
    arr(7.25, 4.5, 5.25, 3.8, 'bytecode')
    arr(2.3, 3.0, 3.0, 3.0, 'call')

    # ISA ops
    ax.text(8.0, 3.5, '18-Opcode ISA:', fontsize=8, fontweight='bold')
    ops = ['NOP, PUSH, POP', 'ADD, SUB, MUL, DIV',
           'AND, OR, XOR, NOT', 'LOAD, STORE', 'JMP, JZ, JNZ',
           'CALL, RET, HALT']
    for i, op in enumerate(ops):
        ax.text(8.0, 3.2 - i*0.25, op, fontsize=6.5, fontfamily='monospace')

    save(fig, 'fig6_microvm_architecture')


# ═══════════════════════════════════════════════════════════════
# Figure 7: Resistance Score Comparison
# ═══════════════════════════════════════════════════════════════
def fig_resistance_scores():
    fig, ax = plt.subplots(figsize=(8, 5))

    categories = ['Level 1\n(Minimal)', 'Level 2\n(Basic)', 'Level 3\n(Standard)',
                  'Level 4\n(Strong)', 'Level 5\n(Maximum)']
    scores = [15, 43, 57, 72, 100]
    colors = [C_ACCENT, C_WARN, C_WARN, C_SECONDARY, C_PRIMARY]

    bars = ax.barh(categories, scores, color=colors, edgecolor=C_DARK, linewidth=0.8,
                   height=0.6)

    # Add score labels
    for bar, score in zip(bars, scores):
        grade = 'F' if score < 20 else 'D' if score < 40 else 'C' if score < 60 else \
                'B' if score < 80 else 'A' if score < 95 else 'A+'
        ax.text(bar.get_width() + 1, bar.get_y() + bar.get_height()/2,
                f'{score}/100 ({grade})', va='center', fontweight='bold', fontsize=9)

    ax.set_xlim(0, 115)
    ax.set_xlabel('Resistance Score', fontsize=11, fontweight='bold')
    ax.set_title('Obfuscation Resistance Score by Protection Level',
                 fontsize=13, fontweight='bold', pad=15)
    ax.axvline(x=50, color=C_ACCENT, linestyle='--', alpha=0.5, label='Min. Recommended')
    ax.legend(fontsize=8)
    ax.spines['top'].set_visible(False)
    ax.spines['right'].set_visible(False)

    save(fig, 'fig7_resistance_scores')


# ═══════════════════════════════════════════════════════════════
# Figure 8: Performance & Size Overhead
# ═══════════════════════════════════════════════════════════════
def fig_performance_overhead():
    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(11, 4.5))

    levels = ['No Obf', 'Level 1', 'Level 2', 'Level 3', 'Level 4', 'Level 5']
    compile_time = [0.15, 0.22, 0.38, 0.65, 1.2, 2.8]
    binary_size_kb = [142, 148, 165, 198, 280, 420]
    runtime_overhead = [1.0, 1.02, 1.08, 1.15, 1.35, 1.8]

    # Compile time
    bars1 = ax1.bar(levels, compile_time, color=[C_BLUE_L] + [C_PRIMARY]*5,
                     edgecolor=C_DARK, linewidth=0.8)
    ax1.set_ylabel('Compilation Time (seconds)', fontweight='bold')
    ax1.set_title('(a) Compilation Time Overhead', fontweight='bold', fontsize=11)
    ax1.spines['top'].set_visible(False)
    ax1.spines['right'].set_visible(False)
    for bar, val in zip(bars1, compile_time):
        ax1.text(bar.get_x() + bar.get_width()/2, bar.get_height() + 0.05,
                f'{val}s', ha='center', fontsize=8, fontweight='bold')
    ax1.tick_params(axis='x', rotation=30)

    # Binary size
    x = np.arange(len(levels))
    ax2.bar(x - 0.2, binary_size_kb, 0.35, label='Binary Size (KB)',
            color=C_PRIMARY, edgecolor=C_DARK, linewidth=0.8)
    ax2_twin = ax2.twinx()
    ax2_twin.plot(x, runtime_overhead, 'o-', color=C_ACCENT, linewidth=2,
                  markersize=6, label='Runtime Overhead (x)')
    ax2.set_xticks(x)
    ax2.set_xticklabels(levels, rotation=30)
    ax2.set_ylabel('Binary Size (KB)', fontweight='bold', color=C_PRIMARY)
    ax2_twin.set_ylabel('Runtime Overhead (x baseline)', fontweight='bold',
                        color=C_ACCENT)
    ax2.set_title('(b) Binary Size & Runtime Overhead', fontweight='bold', fontsize=11)
    ax2.spines['top'].set_visible(False)

    # Combined legend
    lines1 = [mpatches.Patch(color=C_PRIMARY, label='Binary Size')]
    lines2 = ax2_twin.get_lines()
    ax2.legend(handles=lines1 + list(lines2), loc='upper left', fontsize=8)

    fig.tight_layout()
    save(fig, 'fig8_performance_overhead')


# ═══════════════════════════════════════════════════════════════
# Generate all figures
# ═══════════════════════════════════════════════════════════════
if __name__ == "__main__":
    print("Generating research paper figures...")
    fig_system_architecture()
    fig_pipeline_flow()
    fig_cff_transformation()
    fig_bcf_insertion()
    fig_string_encryption()
    fig_microvm_architecture()
    fig_resistance_scores()
    fig_performance_overhead()
    print(f"\nAll figures saved to: {OUT_DIR}/")
