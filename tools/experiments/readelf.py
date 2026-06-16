#!/usr/bin/env python3
#
# Copyright 2026 Google LLC
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

"""
Reimplements "llvm-readelf-19 --headers" as pure standalone python tool,
which prints to stdout, but also returns the structured data using python api.

WARNING: To be used only for testing, CFI verification, and unwind experiments.
"""

import argparse
import ctypes
import io
import struct
import subprocess
import sys
import unicodedata
import zlib
from typing import Any, BinaryIO, ClassVar, Iterator, List, Optional, Tuple

try:
  import zstandard as zstd
except ImportError:
  zstd = None


class ElfError(Exception):
  """Custom exception for ELF parsing errors."""

  pass


class NonELFError(ElfError):
  """Exception raised when the file is not a valid ELF file."""

  pass


# ELF Constants
ELF_TYPES = {
  0: "NONE (none)",
  1: "REL (Relocatable file)",
  2: "EXEC (Executable file)",
  3: "DYN (Shared object file)",
  4: "CORE (Core file)",
}

EM_MIPS = 8
EM_MIPS_RS3_LE = 10
EM_ARM = 40
EM_AMDGPU = 224
EM_TI_C6000 = 140
EM_LOONGARCH = 258
EM_AVR = 83
EM_XTENSA = 94

ELF_MACHINES = {
  0: "None",
  1: "WE32100",
  2: "Sparc",
  3: "Intel 80386",
  4: "MC68000",
  5: "MC88000",
  6: "EM_IAMCU",
  7: "Intel 80860",
  8: "MIPS R3000",
  9: "IBM System/370",
  10: "MIPS R3000 little-endian",
  15: "HPPA",
  17: "Fujitsu VPP500",
  18: "Sparc v8+",
  19: "Intel 80960",
  20: "PowerPC",
  21: "PowerPC64",
  22: "IBM S/390",
  23: "SPU",
  36: "NEC V800 series",
  37: "Fujistsu FR20",
  38: "TRW RH-32",
  39: "Motorola RCE",
  40: "ARM",
  41: "EM_ALPHA",
  42: "Hitachi SH",
  43: "Sparc v9",
  44: "Siemens Tricore",
  45: "ARC",
  46: "Hitachi H8/300",
  47: "Hitachi H8/300H",
  48: "Hitachi H8S",
  49: "Hitachi H8/500",
  50: "Intel IA-64",
  51: "Stanford MIPS-X",
  52: "Motorola Coldfire",
  53: "Motorola MC68HC12 Microcontroller",
  54: "Fujitsu Multimedia Accelerator",
  55: "Siemens PCP",
  56: "Sony nCPU embedded RISC processor",
  57: "Denso NDR1 microprocesspr",
  58: "Motorola Star*Core processor",
  59: "Toyota ME16 processor",
  60: "STMicroelectronics ST100 processor",
  61: "Advanced Logic Corp. TinyJ embedded processor",
  62: "Advanced Micro Devices X86-64",
  63: "Sony DSP processor",
  64: "Digital Equipment Corp. PDP-10",
  65: "Digital Equipment Corp. PDP-11",
  66: "Siemens FX66 microcontroller",
  67: "STMicroelectronics ST9+ 8/16 bit microcontroller",
  68: "STMicroelectronics ST7 8-bit microcontroller",
  69: "Motorola MC68HC16 Microcontroller",
  70: "Motorola MC68HC11 Microcontroller",
  71: "Motorola MC68HC08 Microcontroller",
  72: "Motorola MC68HC05 Microcontroller",
  73: "Silicon Graphics SVx",
  74: "STMicroelectronics ST19 8-bit microcontroller",
  75: "Digital VAX",
  76: "Axis Communications 32-bit embedded processor",
  77: "Infineon Technologies 32-bit embedded cpu",
  78: "Element 14 64-bit DSP processor",
  79: "LSI Logic's 16-bit DSP processor",
  80: "Donald Knuth's educational 64-bit processor",
  81: "Harvard Universitys's machine-independent object format",
  82: "Vitesse Prism",
  83: "Atmel AVR 8-bit microcontroller",
  84: "Fujitsu FR30",
  85: "Mitsubishi D10V",
  86: "Mitsubishi D30V",
  87: "NEC v850",
  88: "Renesas M32R (formerly Mitsubishi M32r)",
  89: "Matsushita MN10300",
  90: "Matsushita MN10200",
  91: "picoJava",
  92: "OpenRISC 32-bit embedded processor",
  93: "EM_ARC_COMPACT",
  94: "Tensilica Xtensa Processor",
  95: "Alphamosaic VideoCore processor",
  96: "Thompson Multimedia General Purpose Processor",
  97: "National Semiconductor 32000 series",
  98: "Tenor Network TPC processor",
  99: "EM_SNP1K",
  100: "STMicroelectronics ST200 microcontroller",
  101: "Ubicom IP2xxx 8-bit microcontrollers",
  102: "MAX Processor",
  103: "National Semiconductor CompactRISC",
  104: "Fujitsu F2MC16",
  105: "Texas Instruments msp430 microcontroller",
  106: "Analog Devices Blackfin",
  107: "S1C33 Family of Seiko Epson processors",
  108: "Sharp embedded microprocessor",
  109: "Arca RISC microprocessor",
  110: "Unicore",
  111: "eXcess 16/32/64-bit configurable embedded CPU",
  112: "Icera Semiconductor Inc. Deep Execution Processor",
  113: "Altera Nios",
  114: "National Semiconductor CRX microprocessor",
  115: "Motorola XGATE embedded processor",
  116: "Infineon Technologies xc16x",
  117: "Renesas M16C",
  118: "Microchip Technology dsPIC30F Digital Signal Controller",
  119: "Freescale Communication Engine RISC core",
  120: "Renesas M32C",
  131: "Altium TSK3000 core",
  132: "Freescale RS08 embedded processor",
  133: "EM_SHARC",
  134: "Cyan Technology eCOG2 microprocessor",
  135: "SUNPLUS S+Core",
  136: "New Japan Radio (NJR) 24-bit DSP Processor",
  137: "Broadcom VideoCore III processor",
  138: "Lattice Mico32",
  139: "Seiko Epson C17 family",
  140: "Texas Instruments TMS320C6000 DSP family",
  141: "Texas Instruments TMS320C2000 DSP family",
  142: "Texas Instruments TMS320C55x DSP family",
  160: "STMicroelectronics 64bit VLIW Data Signal Processor",
  161: "Cypress M8C microprocessor",
  162: "Renesas R32C series microprocessors",
  163: "NXP Semiconductors TriMedia architecture family",
  164: "Qualcomm Hexagon",
  165: "Intel 8051 and variants",
  166: "STMicroelectronics STxP7x family",
  167: "Andes Technology compact code size embedded RISC processor family",
  168: "Cyan Technology eCOG1 microprocessor",
  169: "Dallas Semiconductor MAXQ30 Core microcontrollers",
  170: "New Japan Radio (NJR) 16-bit DSP Processor",
  171: "M2000 Reconfigurable RISC Microprocessor",
  172: "Cray Inc. NV2 vector architecture",
  173: "Renesas RX",
  174: "Imagination Technologies Meta processor architecture",
  175: "MCST Elbrus general purpose hardware architecture",
  176: "Cyan Technology eCOG16 family",
  177: "National Semiconductor CompactRISC 16-bit processor",
  178: "Freescale Extended Time Processing Unit",
  179: "Infineon Technologies SLE9X core",
  180: "EM_L10M",
  181: "EM_K10M",
  183: "AArch64",
  185: "Atmel Corporation 32-bit microprocessor family",
  186: "STMicroeletronics STM8 8-bit microcontroller",
  187: "Tilera TILE64 multicore architecture family",
  188: "Tilera TILEPro multicore architecture family",
  189: "Xilinx MicroBlaze 32-bit RISC soft processor core",
  190: "NVIDIA CUDA architecture",
  191: "Tilera TILE-Gx multicore architecture family",
  192: "EM_CLOUDSHIELD",
  193: "EM_COREA_1ST",
  194: "EM_COREA_2ND",
  195: "EM_ARC_COMPACT2",
  196: "EM_OPEN8",
  197: "Renesas RL78",
  198: "Broadcom VideoCore V processor",
  199: "EM_78KOR",
  200: "EM_56800EX",
  224: "EM_AMDGPU",
  243: "RISC-V",
  244: "EM_LANAI",
  247: "EM_BPF",
  251: "NEC SX-Aurora Vector Engine",
  258: "LoongArch",
}

ELF_OSABIS = {
  0: "UNIX - System V",
  1: "UNIX - HP-UX",
  2: "UNIX - NetBSD",
  3: "UNIX - GNU",
  4: "GNU/Hurd",
  6: "UNIX - Solaris",
  7: "UNIX - AIX",
  8: "UNIX - IRIX",
  9: "UNIX - FreeBSD",
  10: "UNIX - TRU64",  # NOTYPO
  11: "Novell - Modesto",
  12: "UNIX - OpenBSD",
  13: "VMS - OpenVMS",
  14: "HP - Non-Stop Kernel",
  15: "AROS",
  16: "FenixOS",
  17: "CloudABI",
  51: "NVIDIA - CUDA",
  255: "Standalone App",
}

ARM_ELF_OSABIS = {
  65: "ARM FDPIC",
  97: "ARM",
}

AMDGPU_ELF_OSABIS = {
  64: "AMDGPU - HSA",
  65: "AMDGPU - PAL",
  66: "AMDGPU - MESA3D",
}

C6000_ELF_OSABIS = {
  64: "Bare-metal C6000",
  65: "Linux C6000",
}

SEC_TYPES = {
  0: "NULL",
  1: "PROGBITS",
  2: "SYMTAB",
  3: "STRTAB",
  4: "RELA",
  5: "HASH",
  6: "DYNAMIC",
  7: "NOTE",
  8: "NOBITS",
  9: "REL",
  10: "SHLIB",
  11: "DYNSYM",
  14: "INIT_ARRAY",
  15: "FINI_ARRAY",
  16: "PREINIT_ARRAY",
  17: "GROUP",
  18: "SYMTAB SECTION INDICES",
  19: "RELR",
  0x40000014: "CREL",
  0x60000001: "ANDROID_REL",
  0x60000002: "ANDROID_RELA",
  0x6FFFFF00: "ANDROID_RELR",
  0x6FFF4C00: "LLVM_ODRTAB",
  0x6FFF4C01: "LLVM_LINKER_OPTIONS",
  0x6FFF4C03: "LLVM_ADDRSIG",
  0x6FFF4C04: "LLVM_DEPENDENT_LIBRARIES",
  0x6FFF4C05: "LLVM_SYMPART",
  0x6FFF4C06: "LLVM_PART_EHDR",
  0x6FFF4C07: "LLVM_PART_PHDR",
  0x6FFF4C09: "LLVM_CALL_GRAPH_PROFILE",
  0x6FFF4C0A: "LLVM_BB_ADDR_MAP",
  0x6FFF4C0B: "LLVM_OFFLOADING",
  0x6FFF4C0C: "LLVM_LTO",
  0x6FFF4C0D: "LLVM_JT_SIZES",
  0x6FFF4C0E: "LLVM_CFI_JUMP_TABLE",
  0x6FFF4C0F: "LLVM_CALL_GRAPH",
  0x6FFFFFF5: "GNU_ATTRIBUTES",
  0x6FFFFFF6: "GNU_HASH",
  0x6FFFFFFD: "VERDEF",
  0x6FFFFFFE: "VERNEED",
  0x6FFFFFFF: "VERSYM",
}

SEG_TYPES = {
  0: "NULL",
  1: "LOAD",
  2: "DYNAMIC",
  3: "INTERP",
  4: "NOTE",
  5: "SHLIB",
  6: "PHDR",
  7: "TLS",
  0x6464E550: "SUNW_UNWIND",
  0x6474E550: "GNU_EH_FRAME",
  0x6474E551: "GNU_STACK",
  0x6474E552: "GNU_RELRO",
  0x6474E553: "GNU_PROPERTY",
  0x65A3DBE5: "OPENBSD_MUTABLE",
  0x65A3DBE6: "OPENBSD_RANDOMIZE",
  0x65A3DBE7: "OPENBSD_WXNEEDED",
  0x65A3DBE8: "OPENBSD_NOBTCFI",
  0x65A3DBE9: "OPENBSD_SYSCALLS",
  0x65A41BE6: "OPENBSD_BOOTDATA",
}

# Segment types
PT_NULL = 0
PT_LOAD = 1
PT_DYNAMIC = 2
PT_INTERP = 3
PT_NOTE = 4
PT_SHLIB = 5
PT_PHDR = 6
PT_TLS = 7
PT_GNU_EH_FRAME = 0x6474E550
PT_GNU_STACK = 0x6474E551
PT_GNU_RELRO = 0x6474E552
PT_GNU_PROPERTY = 0x6474E553

EM_ARM = 40
EM_X86_64 = 62
EM_AARCH64 = 183
EM_RISCV = 243

# Section types
SHT_NULL = 0
SHT_PROGBITS = 1
SHT_SYMTAB = 2
SHT_STRTAB = 3
SHT_RELA = 4
SHT_HASH = 5
SHT_DYNAMIC = 6
SHT_NOTE = 7
SHT_NOBITS = 8
SHT_REL = 9
SHT_SHLIB = 10
SHT_DYNSYM = 11

# Section flags
SHF_WRITE = 0x1
SHF_ALLOC = 0x2
SHF_EXECINSTR = 0x4
SHF_MERGE = 0x10
SHF_STRINGS = 0x20
SHF_INFO_LINK = 0x40
SHF_LINK_ORDER = 0x80
SHF_OS_NONCONFORMING = 0x100
SHF_GROUP = 0x200
SHF_TLS = 0x400
SHF_COMPRESSED = 0x800
SHF_EXCLUDE = 0x80000000

ELFDATA2LSB = 1
ELFDATA2MSB = 2


def make_elf_structs(is_big_endian):
  base = ctypes.BigEndianStructure if is_big_endian else ctypes.LittleEndianStructure

  class ELFHeader32(base):
    _fields_ = [
      ("e_ident", ctypes.c_ubyte * 16),
      ("e_type", ctypes.c_ushort),
      ("e_machine", ctypes.c_ushort),
      ("e_version", ctypes.c_uint),
      ("e_entry", ctypes.c_uint),
      ("e_phoff", ctypes.c_uint),
      ("e_shoff", ctypes.c_uint),
      ("e_flags", ctypes.c_uint),
      ("e_ehsize", ctypes.c_ushort),
      ("e_phentsize", ctypes.c_ushort),
      ("e_phnum", ctypes.c_ushort),
      ("e_shentsize", ctypes.c_ushort),
      ("e_shnum", ctypes.c_ushort),
      ("e_shstrndx", ctypes.c_ushort),
    ]

  class ELFHeader64(base):
    _fields_ = [
      ("e_ident", ctypes.c_ubyte * 16),
      ("e_type", ctypes.c_ushort),
      ("e_machine", ctypes.c_ushort),
      ("e_version", ctypes.c_uint),
      ("e_entry", ctypes.c_ulonglong),
      ("e_phoff", ctypes.c_ulonglong),
      ("e_shoff", ctypes.c_ulonglong),
      ("e_flags", ctypes.c_uint),
      ("e_ehsize", ctypes.c_ushort),
      ("e_phentsize", ctypes.c_ushort),
      ("e_phnum", ctypes.c_ushort),
      ("e_shentsize", ctypes.c_ushort),
      ("e_shnum", ctypes.c_ushort),
      ("e_shstrndx", ctypes.c_ushort),
    ]

  class ELFSectionHeader32(base):
    _fields_ = [
      ("sh_name", ctypes.c_uint),
      ("sh_type", ctypes.c_uint),
      ("sh_flags", ctypes.c_uint),
      ("sh_addr", ctypes.c_uint),
      ("sh_offset", ctypes.c_uint),
      ("sh_size", ctypes.c_uint),
      ("sh_link", ctypes.c_uint),
      ("sh_info", ctypes.c_uint),
      ("sh_addralign", ctypes.c_uint),
      ("sh_entsize", ctypes.c_uint),
    ]

  class ELFSectionHeader64(base):
    _fields_ = [
      ("sh_name", ctypes.c_uint),
      ("sh_type", ctypes.c_uint),
      ("sh_flags", ctypes.c_ulonglong),
      ("sh_addr", ctypes.c_ulonglong),
      ("sh_offset", ctypes.c_ulonglong),
      ("sh_size", ctypes.c_ulonglong),
      ("sh_link", ctypes.c_uint),
      ("sh_info", ctypes.c_uint),
      ("sh_addralign", ctypes.c_ulonglong),
      ("sh_entsize", ctypes.c_ulonglong),
    ]

  class ELFProgramHeader32(base):
    _fields_ = [
      ("p_type", ctypes.c_uint),
      ("p_offset", ctypes.c_uint),
      ("p_vaddr", ctypes.c_uint),
      ("p_paddr", ctypes.c_uint),
      ("p_filesz", ctypes.c_uint),
      ("p_memsz", ctypes.c_uint),
      ("p_flags", ctypes.c_uint),
      ("p_align", ctypes.c_uint),
    ]

  class ELFProgramHeader64(base):
    _fields_ = [
      ("p_type", ctypes.c_uint),
      ("p_flags", ctypes.c_uint),
      ("p_offset", ctypes.c_ulonglong),
      ("p_vaddr", ctypes.c_ulonglong),
      ("p_paddr", ctypes.c_ulonglong),
      ("p_filesz", ctypes.c_ulonglong),
      ("p_memsz", ctypes.c_ulonglong),
      ("p_align", ctypes.c_ulonglong),
    ]

  class ELFChdr32(base):
    _fields_ = [
      ("ch_type", ctypes.c_uint),
      ("ch_size", ctypes.c_uint),
      ("ch_addralign", ctypes.c_uint),
    ]

  class ELFChdr64(base):
    _fields_ = [
      ("ch_type", ctypes.c_uint),
      ("ch_reserved", ctypes.c_uint),
      ("ch_size", ctypes.c_ulonglong),
      ("ch_addralign", ctypes.c_ulonglong),
    ]

  return (
    ELFHeader32,
    ELFHeader64,
    ELFSectionHeader32,
    ELFSectionHeader64,
    ELFProgramHeader32,
    ELFProgramHeader64,
    ELFChdr32,
    ELFChdr64,
  )


_structs_cache = {}


def get_elf_structs(is_big_endian):
  if is_big_endian not in _structs_cache:
    _structs_cache[is_big_endian] = make_elf_structs(is_big_endian)
  return _structs_cache[is_big_endian]


class ElfFile:
  """A class to parse ELF files."""

  ELFCLASS32 = 1
  ELFCLASS64 = 2
  SHF_COMPRESSED: ClassVar[int] = 0x800

  def __init__(self, data: BinaryIO) -> None:
    self.data = data
    if not self.data.seekable():
      raise ElfError("Input stream must be seekable to parse ELF sections")
    # Get file size
    curr = self.data.tell()
    self.data.seek(0, io.SEEK_END)
    self.file_size = self.data.tell()
    self.data.seek(curr)

    header_info = self._read_elf_header()
    if not header_info:
      raise NonELFError("Invalid ELF file")
    self.elf_header, self.elf_class, self.elf_data = header_info
    self.endian = ">" if self.elf_data == ELFDATA2MSB else "<"

    # Validate section header table bounds
    self.section_headers = []
    self.shstrtab = io.BytesIO(b"")
    self.shnum = self.elf_header.e_shnum
    self.shstrndx_resolved = 0
    self.section_headers_invalid = False
    self.shstrtab_invalid = False
    self.shstrtab_corrupt = False
    self.shstrtab_non_null = False
    self.shstrtab_missing = False
    self.shstrtab_empty = False
    self.shstrtab_out_of_bounds = False

    ELFSectionHeader = (
      self.ELFSectionHeader64 if self.elf_class == ElfFile.ELFCLASS64 else self.ELFSectionHeader32
    )
    expected_shentsize = ctypes.sizeof(ELFSectionHeader)
    if self.elf_header.e_shoff != 0:
      if self.elf_header.e_shentsize != expected_shentsize:
        raise ElfError(f"invalid e_shentsize in ELF header: {self.elf_header.e_shentsize}")
      elif self.elf_header.e_shoff + expected_shentsize > self.file_size:
        shoff = self.elf_header.e_shoff
        raise ElfError(f"section header table goes past the end of the file: e_shoff = 0x{shoff:x}")
      else:
        try:
          self.section_headers, self.shstrtab, self.shnum, self.shstrndx_resolved = (
            self._read_section_headers()
          )
        except ElfError as e:
          if "section table goes past the end of file" in str(e):
            raise
          self.section_headers_invalid = True

    # Validate program header table bounds
    self.program_headers = []
    self.program_headers_invalid = False

    ELFProgramHeader = (
      self.ELFProgramHeader64 if self.elf_class == ElfFile.ELFCLASS64 else self.ELFProgramHeader32
    )
    expected_phentsize = ctypes.sizeof(ELFProgramHeader)
    table_size = self.elf_header.e_phnum * self.elf_header.e_phentsize
    if self.elf_header.e_phoff + table_size > self.file_size:
      self.program_headers_invalid = True
    elif self.elf_header.e_phnum != 0 and self.elf_header.e_phentsize != expected_phentsize:
      self.program_headers_invalid = True
    else:
      try:
        self.program_headers = self._read_program_headers()
      except ElfError:
        self.program_headers_invalid = True

  def _read_elf_header(self) -> Optional[Tuple[Any, int, int]]:
    try:
      header_bytes = self.data.read(16)
      if len(header_bytes) < 16 or header_bytes[0:4] != b"\x7fELF":
        return None

      elf_class = header_bytes[4]
      if elf_class not in [ElfFile.ELFCLASS32, ElfFile.ELFCLASS64]:
        raise ElfError("Invalid ELF class")

      elf_data = header_bytes[5]
      if elf_data not in [ELFDATA2LSB, ELFDATA2MSB]:
        raise ElfError("Invalid ELF data")

      is_big_endian = elf_data == ELFDATA2MSB
      (
        self.ELFHeader32,
        self.ELFHeader64,
        self.ELFSectionHeader32,
        self.ELFSectionHeader64,
        self.ELFProgramHeader32,
        self.ELFProgramHeader64,
        self.ELFChdr32,
        self.ELFChdr64,
      ) = get_elf_structs(is_big_endian)

      self.data.seek(0)
      ELFHeader = self.ELFHeader64 if elf_class == ElfFile.ELFCLASS64 else self.ELFHeader32
      header_data = self.data.read(ctypes.sizeof(ELFHeader))
      if len(header_data) < ctypes.sizeof(ELFHeader):
        raise ElfError("ELF header truncated")
      elf_header = ELFHeader.from_buffer_copy(header_data)

      self.data.seek(0)
      return elf_header, elf_class, elf_data
    except (IndexError, struct.error, ValueError) as e:
      raise ElfError(f"Error reading ELF header: {e}") from e

  def _read_section_headers(self) -> Tuple[List[Any], io.BytesIO, int, int]:
    if self.elf_header.e_shoff == 0:
      return [], io.BytesIO(b""), 0, 0

    self.data.seek(self.elf_header.e_shoff)
    ELFSectionHeader = (
      self.ELFSectionHeader64 if self.elf_class == ElfFile.ELFCLASS64 else self.ELFSectionHeader32
    )
    if self.elf_header.e_shentsize != ctypes.sizeof(ELFSectionHeader):
      raise ElfError(f"invalid e_shentsize in ELF header: {self.elf_header.e_shentsize}")

    first_header_data = self.data.read(ctypes.sizeof(ELFSectionHeader))
    if len(first_header_data) < ctypes.sizeof(ELFSectionHeader):
      raise ElfError("Section header table truncated")
    first_header = ELFSectionHeader.from_buffer_copy(first_header_data)

    shnum = self.elf_header.e_shnum
    if shnum == 0:
      shnum = first_header.sh_size
      if shnum == 0:
        return [], io.BytesIO(b""), 0, 0
      table_size = shnum * ctypes.sizeof(ELFSectionHeader)
      if self.elf_header.e_shoff + table_size > self.file_size:
        raise ElfError("section table goes past the end of file")
    else:
      table_size = shnum * ctypes.sizeof(ELFSectionHeader)
      if self.elf_header.e_shoff + table_size > self.file_size:
        raise ElfError("section table goes past the end of file")

    section_headers = [first_header]
    for _ in range(1, shnum):
      header_data = self.data.read(ctypes.sizeof(ELFSectionHeader))
      if len(header_data) < ctypes.sizeof(ELFSectionHeader):
        raise ElfError("Section header table truncated")
      section_header = ELFSectionHeader.from_buffer_copy(header_data)
      section_headers.append(section_header)

    shstrtab = b""
    shstrndx = self.elf_header.e_shstrndx
    if shstrndx == 0xFFFF:  # SHN_XINDEX
      shstrndx = first_header.sh_link

    if shstrndx != 0:
      if shstrndx >= shnum:
        self.shstrtab_invalid = True
        self.shstrtab_missing = True
      else:
        shstrtab_header = section_headers[shstrndx]
        is_strtab = shstrtab_header.sh_type == 3  # SHT_STRTAB
        if shstrtab_header.sh_size == 0:
          self.shstrtab_empty = True
        if shstrtab_header.sh_offset + shstrtab_header.sh_size > self.file_size:
          self.shstrtab_out_of_bounds = True
          self.shstrtab_invalid = True
        else:
          try:
            shstrtab = self.read_section(shstrtab_header)
            if not shstrtab:
              self.shstrtab_empty = True
              self.shstrtab_invalid = True
            elif shstrtab[-1] != 0:
              self.shstrtab_non_null = True
              self.shstrtab_invalid = True
              shstrtab = b""
          except ElfError:
            self.shstrtab_out_of_bounds = True
            self.shstrtab_invalid = True
            shstrtab = b""

          if not is_strtab:
            self.shstrtab_corrupt = True
    else:
      pass

    return section_headers, io.BytesIO(shstrtab), shnum, shstrndx

  def _read_program_headers(self) -> List[Any]:
    if self.elf_header.e_phnum == 0:
      return []

    self.data.seek(self.elf_header.e_phoff)
    ELFProgramHeader = (
      self.ELFProgramHeader64 if self.elf_class == ElfFile.ELFCLASS64 else self.ELFProgramHeader32
    )
    if self.elf_header.e_phentsize != ctypes.sizeof(ELFProgramHeader):
      self.program_headers_invalid = True
      return []
    phnum = self.elf_header.e_phnum

    table_size = phnum * ctypes.sizeof(ELFProgramHeader)
    if self.elf_header.e_phoff + table_size > self.file_size:
      self.program_headers_invalid = True
      return []

    program_headers = []
    for _ in range(phnum):
      header_data = self.data.read(ctypes.sizeof(ELFProgramHeader))
      if len(header_data) < ctypes.sizeof(ELFProgramHeader):
        self.program_headers_invalid = True
        return []
      program_header = ELFProgramHeader.from_buffer_copy(header_data)
      program_headers.append(program_header)
    return program_headers

  def read_section(self, header: Any) -> bytes:
    if header.sh_size == 0:
      return b""
    if header.sh_offset + header.sh_size > self.file_size:
      off, size, total = header.sh_offset, header.sh_size, self.file_size
      raise ElfError(f"Section offset+size ({off}+{size}) goes past EOF ({total})")
    self.data.seek(header.sh_offset)
    return self.data.read(header.sh_size)

  def decompress_section(self, header: Any, raw_data: bytes) -> bytes:
    if not (header.sh_flags & 0x800):  # SHF_COMPRESSED
      return raw_data

    Chdr = self.ELFChdr64 if self.elf_class == ElfFile.ELFCLASS64 else self.ELFChdr32
    chdr_size = ctypes.sizeof(Chdr)
    if len(raw_data) < chdr_size:
      raise ElfError("Compressed section truncated")

    chdr = Chdr.from_buffer_copy(raw_data[:chdr_size])
    compressed_data = raw_data[chdr_size:]

    if chdr.ch_type == 1:  # ELFCOMPRESS_ZLIB
      try:
        return zlib.decompress(compressed_data)
      except zlib.error as e:
        raise ElfError(f"Zlib decompression error: {e}") from e
    elif chdr.ch_type == 2:  # ELFCOMPRESS_ZSTD
      if zstd is None:
        raise ElfError("Zstd decompression not supported (zstandard not installed)")
      try:
        dctx = zstd.ZstdDecompressor()
        with dctx.stream_reader(compressed_data) as reader:
          return reader.read()
      except Exception as e:
        raise ElfError(f"Zstd decompression error: {e}") from e
    else:
      raise ElfError(f"Unsupported compression type: {chdr.ch_type}")

  def get_section_name(self, header: Any, index: int = 0, strict: bool = False) -> str:
    shstrtab_len = self.shstrtab.getbuffer().nbytes
    if header.sh_name == 0:
      return "" if strict else ("<no-strings>" if shstrtab_len == 0 else "")
    if not strict and (
      self.shstrndx_resolved == 0
      or self.shstrtab_missing
      or self.shstrtab_empty
      or self.shstrtab_non_null
      or self.shstrtab_out_of_bounds
    ):
      return "<no-strings>"
    if header.sh_name >= shstrtab_len:
      raise ElfError(
        f"a section [index {index}] has an invalid sh_name"
        f" (0x{header.sh_name:x}) offset which goes past the end of the"
        " section name string table"
      )
    if shstrtab_len == 0 or self.shstrtab_invalid or (strict and self.shstrtab_corrupt):
      if strict:
        raise ElfError("section header string table is corrupt/invalid")
      return "<no-strings>"
    try:
      self.shstrtab.seek(header.sh_name)
      name_bytes = b""
      while True:
        b = self.shstrtab.read(1)
        if not b or b == b"\x00":
          break
        name_bytes += b
      return name_bytes.decode("utf-8", errors="surrogateescape")
    except Exception:
      self.shstrtab_corrupt = True
      return "<no-strings>"

  def read_interpreter(self, ph: Any) -> Optional[str]:
    if ph.p_type != 3:  # PT_INTERP
      return None
    if ph.p_offset >= self.file_size:
      return None
    self.data.seek(ph.p_offset)
    max_size = self.file_size - ph.p_offset
    data = self.data.read(max_size)
    null_idx = data.find(b"\x00")
    if null_idx == -1:
      return None
    data = data[:null_idx]
    return data.decode("utf-8", errors="surrogateescape")


# Helper functions for formatting
def get_type_string(val: int) -> str:
  if val in ELF_TYPES:
    return ELF_TYPES[val]
  if 0xFE00 <= val <= 0xFEFF:
    return f"OS Specific: ({val:x})"
  if 0xFF00 <= val <= 0xFFFF:
    return f"Processor Specific: ({val:x})"
  return f"<unknown>: {val:x}"


_ARCH_SEC_TYPES = {
  EM_ARM: {
    0x70000001: "ARM_EXIDX",
    0x70000002: "ARM_PREEMPTMAP",
    0x70000003: "ARM_ATTRIBUTES",
    0x70000004: "ARM_DEBUGOVERLAY",
    0x70000005: "ARM_OVERLAYSECTION",
  },
  EM_X86_64: {
    0x70000001: "X86_64_UNWIND",
  },
  EM_RISCV: {
    0x70000003: "RISCV_ATTRIBUTES",
  },
}


def get_sec_type_string(machine: int, val: int) -> str:
  if val in SEC_TYPES:
    return SEC_TYPES[val]

  if 0x70000000 <= val <= 0x7FFFFFFF:
    if machine in _ARCH_SEC_TYPES and val in _ARCH_SEC_TYPES[machine]:
      return _ARCH_SEC_TYPES[machine][val]
    return f"LOPROC+0x{val - 0x70000000:X}"

  if val >= 0x80000000:
    return f"LOUSER+0x{val - 0x80000000:X}"
  if val >= 0x60000000:
    return f"LOOS+0x{val - 0x60000000:X}"
  return f"0x{val:X}: <unknown>"


_ARCH_SEG_TYPES = {
  EM_RISCV: {0x70000003: "ATTRIBUTES"},
  EM_ARM: {0x70000001: "EXIDX"},
  EM_MIPS: {
    0x70000000: "REGINFO",
    0x70000001: "RTPROC",
    0x70000002: "OPTIONS",
    0x70000003: "ABIFLAGS",
  },
  EM_MIPS_RS3_LE: {
    0x70000000: "REGINFO",
    0x70000001: "RTPROC",
    0x70000002: "OPTIONS",
    0x70000003: "ABIFLAGS",
  },
}


def get_p_type_string(machine: int, val: int) -> str:
  if machine in _ARCH_SEG_TYPES and val in _ARCH_SEG_TYPES[machine]:
    return _ARCH_SEG_TYPES[machine][val]
  if val in SEG_TYPES:
    return SEG_TYPES[val]
  return f"<unknown>: {val:#x}"


def get_sec_flags_string(machine: int, osabi: int, flags: int) -> str:
  SHF_WRITE = 0x1
  SHF_ALLOC = 0x2
  SHF_EXECINSTR = 0x4
  SHF_MERGE = 0x10
  SHF_STRINGS = 0x20
  SHF_INFO_LINK = 0x40
  SHF_LINK_ORDER = 0x80
  SHF_OS_NONCONFORMING = 0x100
  SHF_GROUP = 0x200
  SHF_TLS = 0x400
  SHF_COMPRESSED = 0x800
  SHF_GNU_RETAIN = 0x200000
  SHF_EXCLUDE = 0x80000000

  SHF_X86_64_LARGE = 0x10000000
  SHF_ARM_PURECODE = 0x20000000

  EM_ARM = 40
  EM_X86_64 = 62

  flags_list = [
    (SHF_WRITE, "W"),
    (SHF_ALLOC, "A"),
    (SHF_EXECINSTR, "X"),
    (SHF_MERGE, "M"),
    (SHF_STRINGS, "S"),
    (SHF_INFO_LINK, "I"),
    (SHF_LINK_ORDER, "L"),
    (SHF_OS_NONCONFORMING, "O"),
    (SHF_GROUP, "G"),
    (SHF_TLS, "T"),
    (SHF_COMPRESSED, "C"),
    (SHF_EXCLUDE, "E"),
  ]

  if osabi == 6:
    flags_list.append((0x00100000, "R"))
  else:
    flags_list.append((SHF_GNU_RETAIN, "R"))

  if machine == EM_ARM:
    flags_list.append((SHF_ARM_PURECODE, "y"))
  elif machine == EM_X86_64:
    flags_list.append((SHF_X86_64_LARGE, "l"))

  res = ""
  has_os_flag = False
  has_proc_flag = False
  has_unknown_flag = False

  SHF_MASKOS = 0x0FF00000
  SHF_MASKPROC = 0xF0000000

  while flags != 0:
    flag = flags & -flags
    flags &= ~flag

    found = False
    for val, name in flags_list:
      if val == flag:
        res += name
        found = True
        break

    if found:
      continue

    if flag & SHF_MASKOS:
      has_os_flag = True
      flags &= (~SHF_MASKOS) & 0xFFFFFFFF
    elif flag & SHF_MASKPROC:
      has_proc_flag = True
      flags &= (~SHF_MASKPROC) & 0xFFFFFFFF
    else:
      has_unknown_flag = True

  if has_os_flag:
    res += "o"
  if has_proc_flag:
    res += "p"
  if has_unknown_flag:
    res += "x"

  return res


def get_p_flags_string(flags: int) -> str:
  # Format as left aligned 3 chars: R, W, E
  r = "R" if flags & 4 else " "
  w = "W" if flags & 2 else " "
  e = "E" if flags & 1 else " "
  return f"{r}{w}{e}"


# Section to Segment mapping helpers
def wrap_to_class(val: int, elf_class: int) -> int:
  if elf_class == ElfFile.ELFCLASS64:
    return val & 0xFFFFFFFFFFFFFFFF
  else:
    return val & 0xFFFFFFFF


def check_section_offsets(phdr: Any, sec: Any, elf_class: int) -> bool:
  if sec.sh_type == SHT_NOBITS:
    return True
  if sec.sh_offset < phdr.p_offset:
    return False
  size = 1 if sec.sh_size == 0 else sec.sh_size
  lhs = wrap_to_class(sec.sh_offset + size, elf_class)
  rhs = wrap_to_class(phdr.p_offset + phdr.p_filesz, elf_class)
  return lhs <= rhs


def check_section_vma(phdr: Any, sec: Any, elf_class: int) -> bool:
  if not (sec.sh_flags & SHF_ALLOC):
    return True
  if sec.sh_addr < phdr.p_vaddr:
    return False
  is_tbss = (sec.sh_type == SHT_NOBITS) and ((sec.sh_flags & SHF_TLS) != 0)
  is_tbss_in_non_tls = is_tbss and phdr.p_type != PT_TLS
  vma = 1 if sec.sh_size == 0 or is_tbss_in_non_tls else sec.sh_size
  lhs = wrap_to_class(sec.sh_addr + vma, elf_class)
  rhs = wrap_to_class(phdr.p_vaddr + phdr.p_memsz, elf_class)
  return lhs <= rhs


def is_section_in_segment(phdr: Any, sec: Any, elf_class: int) -> bool:
  return check_section_offsets(phdr, sec, elf_class) and check_section_vma(phdr, sec, elf_class)


def check_tls_sections(phdr: Any, sec: Any) -> bool:
  if sec.sh_flags & SHF_TLS:
    if sec.sh_type == SHT_NOBITS:
      return phdr.p_type == PT_TLS
    return phdr.p_type in (PT_TLS, PT_LOAD, PT_GNU_RELRO)
  return phdr.p_type != PT_TLS


def check_pt_dynamic(phdr: Any, sec: Any) -> bool:
  if phdr.p_type != PT_DYNAMIC or phdr.p_memsz == 0 or sec.sh_size != 0:
    return True
  check_offset = (sec.sh_type == SHT_NOBITS) or (
    sec.sh_offset > phdr.p_offset and sec.sh_offset < phdr.p_offset + phdr.p_filesz
  )
  check_va = not (sec.sh_flags & SHF_ALLOC) or (
    sec.sh_addr > phdr.p_vaddr and sec.sh_addr < phdr.p_memsz
  )
  return check_offset and check_va


# Formatted writer to match LLVM PadToColumn behavior
class FormattedWriter:
  def __init__(self) -> None:
    self.buf = ""
    self.display_col = 0
    self.state = 0
    self.seq = bytearray()

  def _write_bytes(self, raw_bytes: bytes) -> None:
    for b in raw_bytes:
      if self.state == 0:
        if b < 128:
          if b == 9:  # tab
            self.display_col += (8 - (self.display_col & 0x7)) & 0x7
          elif b in (10, 13):  # \n, \r
            self.display_col = 0
          elif b < 32 or b == 127:
            # Control char. Width 0.
            pass
          else:
            self.display_col += 1
        elif 192 <= b <= 223:
          self.state = 1
          self.seq.append(b)
        elif 224 <= b <= 239:
          self.state = 2
          self.seq.append(b)
        elif 240 <= b <= 247:
          self.state = 3
          self.seq.append(b)
        elif 248 <= b <= 251:
          self.state = 4
          self.seq.append(b)
        elif 252 <= b <= 255:
          self.state = 5
          self.seq.append(b)
        else:  # 128 <= b <= 191
          # Invalid leading byte in ACCEPT state.
          # Treated as non-printable (width -1 -> 0)
          pass
      else:
        self.seq.append(b)
        self.state -= 1
        if self.state == 0:
          # Check validity
          try:
            char = self.seq.decode("utf-8")
            if unicodedata.combining(char) != 0 or unicodedata.category(char) in (
              "Cc",
              "Cf",
              "Cs",
              "Co",
              "Cn",
              "Me",
              "Mn",
            ):
              # Non-printable / zero-width control / combining. Width 0.
              pass
            elif unicodedata.east_asian_width(char) in ("W", "F"):
              # Double width character. Width 2.
              self.display_col += 2
            else:
              self.display_col += 1
          except UnicodeDecodeError:
            # Invalid. Width -2.
            self.display_col -= 2
          self.seq.clear()

  def write(self, s: str) -> None:
    self.buf += s
    self._write_bytes(s.encode("utf-8", "surrogateescape"))

  def pad_to_column(self, col: int) -> None:
    if self.display_col < col:
      padding = col - self.display_col
    else:
      padding = 1

    spaces = " " * padding
    self.write(spaces)

  def print_field(self, s: str, col: int) -> None:
    if col != 0:
      self.pad_to_column(col)
    self.write(s)

  def get_value(self) -> str:
    return self.buf

  def clear(self) -> None:
    self.buf = ""


def format_elf_header_field(key: str, val: str) -> str:
  prefix = "  " + key
  padding = 37 - len(prefix)
  if padding < 0:
    padding = 1
  return prefix + " " * padding + val


def format_hex(val: int, width: int) -> str:
  hex_width = width - 2
  hex_width = max(hex_width, 1)
  return f"0x{val:0{hex_width}x}"


EF_RISCV_RVC = 0x0001
EF_RISCV_FLOAT_ABI_SINGLE = 0x0002
EF_RISCV_FLOAT_ABI_DOUBLE = 0x0004
EF_RISCV_FLOAT_ABI_QUAD = 0x0006
EF_RISCV_RVE = 0x0008
EF_RISCV_TSO = 0x0010

RISCV_FLAGS = [
  (EF_RISCV_RVC, "RVC"),
  (EF_RISCV_FLOAT_ABI_SINGLE, "single-float ABI"),
  (EF_RISCV_FLOAT_ABI_DOUBLE, "double-float ABI"),
  (EF_RISCV_FLOAT_ABI_QUAD, "quad-float ABI"),
  (EF_RISCV_RVE, "RVE"),
  (EF_RISCV_TSO, "TSO"),
]


def decode_riscv_flags(flags: int) -> str:
  res = []
  for val, name in RISCV_FLAGS:
    if (flags & val) == val:
      res.append(name)
  return ", ".join(res)


EF_LOONGARCH_ABI_SOFT_FLOAT = 0x1
EF_LOONGARCH_ABI_SINGLE_FLOAT = 0x2
EF_LOONGARCH_ABI_DOUBLE_FLOAT = 0x3
EF_LOONGARCH_ABI_MODIFIER_MASK = 0x7

EF_LOONGARCH_OBJABI_V0 = 0x0
EF_LOONGARCH_OBJABI_V1 = 0x40
EF_LOONGARCH_OBJABI_MASK = 0xC0


def decode_avr_flags(flags: int) -> str:
  arch = flags & 0x7F
  parts = []
  avr_map = {
    1: "EF_AVR_ARCH_AVR1",
    2: "EF_AVR_ARCH_AVR2",
    25: "EF_AVR_ARCH_AVR25",
    3: "EF_AVR_ARCH_AVR3",
    31: "EF_AVR_ARCH_AVR31",
    35: "EF_AVR_ARCH_AVR35",
    4: "EF_AVR_ARCH_AVR4",
    5: "EF_AVR_ARCH_AVR5",
    51: "EF_AVR_ARCH_AVR51",
    6: "EF_AVR_ARCH_AVR6",
    100: "EF_AVR_ARCH_AVRTINY",
    101: "EF_AVR_ARCH_XMEGA1",
    102: "EF_AVR_ARCH_XMEGA2",
    103: "EF_AVR_ARCH_XMEGA3",
    104: "EF_AVR_ARCH_XMEGA4",
    105: "EF_AVR_ARCH_XMEGA5",
    106: "EF_AVR_ARCH_XMEGA6",
    107: "EF_AVR_ARCH_XMEGA7",
  }
  if arch in avr_map:
    parts.append(avr_map[arch])

  if flags & 0x80:
    parts.append("relaxable")
  return ", ".join(parts)


AMDGPU_MACHS = {
  0x01: "r600",
  0x02: "r630",
  0x03: "rs880",
  0x04: "rv670",
  0x05: "rv710",
  0x06: "rv730",
  0x07: "rv770",
  0x08: "cedar",
  0x09: "cypress",
  0x0A: "juniper",
  0x0B: "redwood",
  0x0C: "sumo",
  0x0D: "barts",
  0x0E: "caicos",
  0x0F: "cayman",
  0x10: "turks",
  0x20: "gfx600",
  0x21: "gfx601",
  0x22: "gfx700",
  0x23: "gfx701",
  0x24: "gfx702",
  0x25: "gfx703",
  0x26: "gfx704",
  0x28: "gfx801",
  0x29: "gfx802",
  0x2A: "gfx803",
  0x2B: "gfx810",
  0x2C: "gfx900",
  0x2D: "gfx902",
  0x2E: "gfx904",
  0x2F: "gfx906",
  0x30: "gfx908",
  0x31: "gfx909",
  0x32: "gfx90c",
  0x33: "gfx1010",
  0x34: "gfx1011",
  0x35: "gfx1012",
  0x36: "gfx1030",
  0x37: "gfx1031",
  0x38: "gfx1032",
  0x39: "gfx1033",
  0x3A: "gfx602",
  0x3B: "gfx705",
  0x3C: "gfx805",
  0x3D: "gfx1035",
  0x3E: "gfx1034",
  0x3F: "gfx90a",
  0x40: "gfx940",
  0x41: "gfx1100",
  0x42: "gfx1013",
  0x43: "gfx1150",
  0x44: "gfx1103",
  0x45: "gfx1036",
  0x46: "gfx1101",
  0x47: "gfx1102",
  0x48: "gfx1200",
  0x4A: "gfx1151",
  0x4B: "gfx941",
  0x4C: "gfx942",
  0x4E: "gfx1201",
  0x51: "gfx9-generic",
  0x52: "gfx10-1-generic",
  0x53: "gfx10-3-generic",
  0x54: "gfx11-generic",
  0x55: "gfx1152",
  0x59: "gfx12-generic",
}


def decode_amdgpu_flags(flags: int, abiversion: int) -> str:
  if abiversion not in (0, 1, 2, 3, 4):
    return ""

  parts = []
  mach = flags & 0xFF
  if mach in AMDGPU_MACHS:
    parts.append(AMDGPU_MACHS[mach])

  if abiversion in (0, 1):
    if flags & 0x100:
      parts.append("xnack")
    if flags & 0x200:
      parts.append("sramecc")
  elif abiversion in (2, 3, 4):
    xnack = flags & 0x300
    xnack_map = {0x100: "xnack", 0x200: "xnack-", 0x300: "xnack+"}
    if xnack in xnack_map:
      parts.append(xnack_map[xnack])

    sramecc = flags & 0xC00
    sramecc_map = {0x400: "sramecc", 0x800: "sramecc-", 0xC00: "sramecc+"}
    if sramecc in sramecc_map:
      parts.append(sramecc_map[sramecc])

    if abiversion == 4:
      generic_v = flags & 0xFF000000
      if generic_v:
        if not parts:
          parts.append("")
        parts.append(f"generic_v{generic_v >> 24}")

  return ", ".join(parts)


def decode_xtensa_flags(flags: int) -> str:
  parts = []
  xt_flags = [(0x100, "EF_XTENSA_XT_INSN"), (0x200, "EF_XTENSA_XT_LIT")]
  for mask, name in xt_flags:
    if flags & mask:
      parts.append(name)
  return ", ".join(parts)


def decode_loongarch_flags(flags: int) -> str:
  parts = []
  abi = flags & EF_LOONGARCH_ABI_MODIFIER_MASK
  abi_map = {
    EF_LOONGARCH_ABI_SOFT_FLOAT: "SOFT-FLOAT",
    EF_LOONGARCH_ABI_SINGLE_FLOAT: "SINGLE-FLOAT",
    EF_LOONGARCH_ABI_DOUBLE_FLOAT: "DOUBLE-FLOAT",
  }
  if abi in abi_map:
    parts.append(abi_map[abi])

  objabi = flags & EF_LOONGARCH_OBJABI_MASK
  if objabi == EF_LOONGARCH_OBJABI_V1:
    parts.append("OBJ-v1")
  return ", ".join(parts)


def decode_mips_flags(flags: int) -> str:
  parts = []
  bit_flags = [
    (0x00000001, "noreorder"),
    (0x00000002, "pic"),
    (0x00000004, "cpic"),
    (0x00000020, "abi2"),
    (0x00000100, "32bitmode"),
    (0x00000200, "fp64"),
    (0x00000400, "nan2008"),
  ]
  for mask, name in bit_flags:
    if flags & mask:
      parts.append(name)

  abi = flags & 0x0000F000
  abi_map = {
    0x00001000: "o32",
    0x00002000: "o64",
    0x00003000: "eabi32",
    0x00004000: "eabi64",
  }
  if abi in abi_map:
    parts.append(abi_map[abi])

  mach = flags & 0x00FF0000
  mach_map = {
    0x00810000: "3900",
    0x00820000: "4010",
    0x00830000: "4100",
    0x00850000: "4650",
    0x00870000: "4120",
    0x00880000: "4111",
    0x008A0000: "sb1",
    0x008B0000: "octeon",
    0x008C0000: "xlr",
    0x008D0000: "octeon2",
    0x008E0000: "octeon3",
    0x00910000: "5400",
    0x00920000: "5900",
    0x00980000: "5500",
    0x00990000: "9000",
    0x00A00000: "loongson-2e",
    0x00A10000: "loongson-2f",
    0x00A20000: "loongson-3a",
  }
  if mach in mach_map:
    parts.append(mach_map[mach])

  upper_flags = [
    (0x02000000, "micromips"),
    (0x04000000, "mips16"),
    (0x08000000, "mdmx"),
  ]
  for mask, name in upper_flags:
    if flags & mask:
      parts.append(name)

  arch = flags & 0xF0000000
  arch_map = {
    0x10000000: "mips2",
    0x20000000: "mips3",
    0x30000000: "mips4",
    0x40000000: "mips5",
    0x50000000: "mips32",
    0x60000000: "mips64",
    0x70000000: "mips32r2",
    0x80000000: "mips64r2",
    0x90000000: "mips32r6",
    0xA0000000: "mips64r6",
  }
  if arch in arch_map:
    parts.append(arch_map[arch])

  return ", ".join(parts)


def decode_machine_flags(mach_val: int, flags: int, abiver_val: int) -> str:
  decoded = ""
  if mach_val == EM_RISCV:
    decoded = decode_riscv_flags(flags)
  elif mach_val == EM_LOONGARCH:
    decoded = decode_loongarch_flags(flags)
  elif mach_val == EM_MIPS:
    decoded = decode_mips_flags(flags)
  elif mach_val == EM_AVR:
    decoded = decode_avr_flags(flags)
  elif mach_val == EM_AMDGPU:
    decoded = decode_amdgpu_flags(flags, abiver_val)
  elif mach_val == EM_XTENSA:
    decoded = decode_xtensa_flags(flags)
  return f", {decoded}" if decoded else ""


# Dumper functions
def dump_elf_header(elf: ElfFile) -> Iterator[str]:
  h = elf.elf_header
  ident = h.e_ident
  magic_str = " ".join(f"{b:02x}" for b in ident)

  class_str = {1: "ELF32", 2: "ELF64"}.get(ident[4], f"<unknown: {ident[4]:x}>")
  data_str = {1: "2's complement, little endian", 2: "2's complement, big endian"}.get(
    ident[5], f"<unknown: {ident[5]:x}>"
  )

  version_val = ident[6]
  version_str = f"{version_val:X}"
  if h.e_version == 1:  # EV_CURRENT
    version_str += " (current)"

  osabi_val = ident[7]
  osabi_str = None
  if 64 <= osabi_val <= 255:
    if h.e_machine == EM_ARM:
      osabi_str = ARM_ELF_OSABIS.get(osabi_val, f"{osabi_val:x}")
    elif h.e_machine == EM_AMDGPU:
      osabi_str = AMDGPU_ELF_OSABIS.get(osabi_val, f"{osabi_val:x}")

  if osabi_str is None:
    osabi_str = ELF_OSABIS.get(osabi_val, f"{osabi_val:x}")

  abiver_val = ident[8]
  abiver_str = str(abiver_val)

  type_val = h.e_type
  type_str = get_type_string(type_val)

  mach_val = h.e_machine
  mach_str = ELF_MACHINES.get(mach_val, f"{mach_val:x}")

  ver_str = f"0x{h.e_version:X}"
  entry_str = f"0x{h.e_entry:X}"
  phoff_str = f"{h.e_phoff} (bytes into file)"
  shoff_str = f"{h.e_shoff} (bytes into file)"

  flags_str = f"0x{h.e_flags:X}{decode_machine_flags(mach_val, h.e_flags, abiver_val)}"

  yield "ELF Header:"
  yield f"  Magic:   {magic_str}"
  yield format_elf_header_field("Class:", class_str)
  yield format_elf_header_field("Data:", data_str)
  yield format_elf_header_field("Version:", version_str)
  yield format_elf_header_field("OS/ABI:", osabi_str)
  yield format_elf_header_field("ABI Version:", abiver_str)
  yield format_elf_header_field("Type:", type_str)
  yield format_elf_header_field("Machine:", mach_str)
  yield format_elf_header_field("Version:", ver_str)
  yield format_elf_header_field("Entry point address:", entry_str)
  yield format_elf_header_field("Start of program headers:", phoff_str)
  yield format_elf_header_field("Start of section headers:", shoff_str)
  yield format_elf_header_field("Flags:", flags_str)
  yield format_elf_header_field("Size of this header:", f"{h.e_ehsize} (bytes)")
  yield format_elf_header_field("Size of program headers:", f"{h.e_phentsize} (bytes)")
  yield format_elf_header_field("Number of program headers:", str(h.e_phnum))
  yield format_elf_header_field("Size of section headers:", f"{h.e_shentsize} (bytes)")
  if h.e_shnum != 0:
    shnum_str = str(h.e_shnum)
  elif elf.section_headers_invalid:
    shnum_str = "<?>"
  elif not elf.section_headers:
    shnum_str = "0"
  else:
    shnum_str = f"0 ({elf.shnum})"
  yield format_elf_header_field("Number of section headers:", shnum_str)

  if h.e_shstrndx == 0xFFFF:
    if elf.section_headers_invalid:
      shstrndx_str = "<?>"
    elif not elf.section_headers:
      shstrndx_str = "65535 (corrupt: out of range)"
    else:
      shstrndx_str = f"65535 ({elf.shstrndx_resolved})"
  else:
    shstrndx_str = str(h.e_shstrndx)
  yield format_elf_header_field("Section header string table index:", shstrndx_str)


def dump_section_headers(elf: ElfFile) -> Iterator[str]:
  if not elf.section_headers and not elf.section_headers_invalid:
    yield ""
    yield "There are no sections in this file."
    return

  yield f"There are {elf.shnum} section headers, starting at offset {elf.elf_header.e_shoff:#x}:"
  yield ""
  yield "Section Headers:"

  if elf.elf_class == ElfFile.ELFCLASS64:
    yield "  [Nr] Name              Type            Address          Off    Size   ES Flg Lk Inf Al"
  else:
    yield "  [Nr] Name              Type            Address  Off    Size   ES Flg Lk Inf Al"

  if elf.section_headers_invalid:
    raise ElfError("Section header table is invalid or truncated")

  bias = 0 if elf.elf_class == ElfFile.ELFCLASS64 else 8

  for i, h in enumerate(elf.section_headers):
    name = elf.get_section_name(h, i)
    type_str = get_sec_type_string(elf.elf_header.e_machine, h.sh_type)

    addr_width = 16 if elf.elf_class == ElfFile.ELFCLASS64 else 8
    addr_str = f"{h.sh_addr:0{addr_width}x}"
    off_str = f"{h.sh_offset:06x}"
    size_str = f"{h.sh_size:06x}"
    es_str = f"{h.sh_entsize:02x}"

    flags_str = get_sec_flags_string(
      elf.elf_header.e_machine, elf.elf_header.e_ident[7], h.sh_flags
    )
    lk_str = str(h.sh_link)
    inf_str = str(h.sh_info)
    al_str = str(h.sh_addralign)

    writer = FormattedWriter()
    writer.pad_to_column(2)
    writer.write(f"[{i!s:>2s}]")

    writer.print_field(name, 7)
    writer.print_field(type_str, 25)
    writer.print_field(addr_str, 41)
    writer.print_field(off_str, 58 - bias)
    writer.print_field(size_str, 65 - bias)
    writer.print_field(es_str, 72 - bias)

    writer.pad_to_column(75 - bias)
    writer.write(f"{flags_str:>3s}")

    writer.pad_to_column(79 - bias)
    writer.write(f"{lk_str:>2s}")

    writer.pad_to_column(82 - bias)
    writer.write(f"{inf_str:>3s}")

    writer.pad_to_column(86 - bias)
    writer.write(f"{al_str:>2s}")

    yield writer.get_value()

  yield "Key to Flags:"
  yield "  W (write), A (alloc), X (execute), M (merge), S (strings), I (info),"
  yield "  L (link order), O (extra OS processing required), G (group), T (TLS),"
  yield "  C (compressed), x (unknown), o (OS specific), E (exclude),"

  mach = elf.elf_header.e_machine
  extra = ""
  if mach == EM_X86_64:
    extra = ", l (large)"
  elif mach == EM_ARM:
    extra = ", y (purecode)"

  yield f"  R (retain){extra}, p (processor specific)"


def dump_program_headers(elf: ElfFile, writer: Optional[FormattedWriter] = None) -> Iterator[str]:
  if writer is None:
    writer = FormattedWriter()

  def write_line(s: str) -> str:
    writer.write(s + "\n")
    val = writer.get_value()
    writer.clear()
    return val.rstrip("\n")

  yield write_line("")
  if elf.elf_header.e_phnum == 0:
    yield write_line("There are no program headers in this file.")
    return

  type_val = elf.elf_header.e_type
  type_str = ELF_TYPES.get(type_val, f"{type_val:x}")

  yield write_line(f"Elf file type is {type_str}")
  yield write_line(f"Entry point 0x{elf.elf_header.e_entry:x}")
  phnum, phoff = elf.elf_header.e_phnum, elf.elf_header.e_phoff
  yield write_line(f"There are {phnum} program headers, starting at offset {phoff}")
  yield write_line("")
  yield write_line("Program Headers:")

  if elf.elf_class == ElfFile.ELFCLASS64:
    yield write_line(
      "  Type           Offset   VirtAddr           PhysAddr           FileSiz  MemSiz   Flg Align"
    )
  else:
    yield write_line("  Type           Offset   VirtAddr   PhysAddr   FileSiz MemSiz  Flg Align")

  if elf.program_headers_invalid:
    return

  bias = 8 if elf.elf_class == ElfFile.ELFCLASS64 else 0
  width = 18 if elf.elf_class == ElfFile.ELFCLASS64 else 10
  size_width = 8 if elf.elf_class == ElfFile.ELFCLASS64 else 7

  for ph in elf.program_headers:
    type_name = get_p_type_string(elf.elf_header.e_machine, ph.p_type)
    off_str = format_hex(ph.p_offset, 8)
    vaddr_str = format_hex(ph.p_vaddr, width)
    paddr_str = format_hex(ph.p_paddr, width)
    filesz_str = format_hex(ph.p_filesz, size_width)
    memsz_str = format_hex(ph.p_memsz, size_width)
    flags_str = get_p_flags_string(ph.p_flags)
    align_str = format_hex(ph.p_align, 1)

    writer.print_field(type_name, 2)
    writer.print_field(off_str, 17)
    writer.print_field(vaddr_str, 26)
    writer.print_field(paddr_str, 37 + bias)
    writer.print_field(filesz_str, 48 + bias)
    writer.print_field(memsz_str, 56 + bias)
    writer.print_field(flags_str, 64 + bias)
    writer.print_field(align_str, 68 + bias)

    writer.write("\n")
    val = writer.get_value()
    writer.clear()
    yield val.rstrip("\n")

    if ph.p_type == 3:  # PT_INTERP
      interp = elf.read_interpreter(ph)
      if interp is not None:
        yield write_line(f"      [Requesting program interpreter: {interp}]")


def dump_section_to_segment_mapping(elf: ElfFile) -> Iterator[str]:
  yield ""
  yield " Section to Segment mapping:"
  yield "  Segment Sections..."

  if elf.program_headers_invalid:
    return

  if elf.shstrndx_resolved != 0 and (elf.shstrndx_resolved >= len(elf.section_headers)):
    raise ElfError(f"section header string table index {elf.shstrndx_resolved} does not exist")
  if elf.shstrndx_resolved != 0 and (elf.shstrtab_corrupt or elf.shstrtab_invalid):
    raise ElfError("section header string table is corrupt/invalid")

  belongs_to_segment = set()

  for phnum, ph in enumerate(elf.program_headers):
    sections = []
    for sec_idx, sec in enumerate(elf.section_headers):
      if sec.sh_type == SHT_NULL:
        continue
      if (
        is_section_in_segment(ph, sec, elf.elf_class)
        and check_tls_sections(ph, sec)
        and check_pt_dynamic(ph, sec)
      ):
        name = elf.get_section_name(sec, index=sec_idx, strict=True).replace("<no-strings>", "")
        sections.append(name + " ")
        belongs_to_segment.add(id(sec))

    sec_str = "".join(sections)
    yield f"   {phnum:02d}     {sec_str}"

  # None segment
  if not elf.section_headers:
    return
  none_sections = []
  for sec_idx, sec in enumerate(elf.section_headers):
    if id(sec) not in belongs_to_segment:
      name = elf.get_section_name(sec, index=sec_idx, strict=True).replace("<no-strings>", "")
      none_sections.append(name + " ")

  if not none_sections:
    return

  sec_str = "".join(none_sections)
  yield f"   None  {sec_str}"


def read_elf(elf_file: str) -> Iterator[str]:
  with open(elf_file, "rb") as f:
    elf = ElfFile(f)
    yield from dump_elf_header(elf)
    yield from dump_section_headers(elf)
    yield from dump_program_headers(elf)
    yield from dump_section_to_segment_mapping(elf)


def compare_output(
  llvm_lines: List[str], our_lines: List[str]
) -> Optional[Tuple[List[str], List[str], int]]:
  if llvm_lines == our_lines:
    return None

  first_diff = -1
  for i, (line1, line2) in enumerate(zip(llvm_lines, our_lines)):
    if line1 != line2:
      first_diff = i
      break

  if first_diff == -1 and len(llvm_lines) != len(our_lines):
    first_diff = min(len(llvm_lines), len(our_lines))

  if first_diff == -1:
    return None
  return llvm_lines, our_lines, first_diff


def main() -> None:
  parser = argparse.ArgumentParser(description="reimplements llvm-readelf-19 --headers")
  parser.add_argument("--headers", action="store_true", help="Dump ELF headers")
  parser.add_argument("--diff", action="store_true", help="Compare output with llvm-readelf-19")
  parser.add_argument("elf_files", nargs="+", help="ELF files to parse")

  args = parser.parse_args()

  if args.diff:
    for elf_file in args.elf_files:
      try:
        llvm_output = subprocess.check_output(
          ["llvm-readelf-19", "--headers", elf_file],
          text=True,
          errors="surrogateescape",
          stderr=subprocess.PIPE,
        )
      except FileNotFoundError:
        print("llvm-readelf-19 not found", file=sys.stderr)
        return
      except subprocess.CalledProcessError as e:
        print(f"llvm-readelf-19 failed for {elf_file}: {e.stderr}", file=sys.stderr)
        return

      # Remove empty lines at the end of output
      llvm_lines = llvm_output.splitlines()
      while llvm_lines and not llvm_lines[-1].strip():
        llvm_lines.pop()

      our_lines = list(read_elf(elf_file))
      while our_lines and not our_lines[-1].strip():
        our_lines.pop()

      mismatch = compare_output(llvm_lines, our_lines)
      if not mismatch:
        print("OK")
      else:
        expected, actual, diff_index = mismatch
        print(f"=== llvm-readelf output for {elf_file} ===")
        for i, line in enumerate(expected):
          prefix = "->" if i == diff_index else "  "
          print(f"{prefix}{line}")
        print(f"=== readelf.py output for {elf_file} ===")
        for i, line in enumerate(actual):
          prefix = "->" if i == diff_index else "  "
          print(f"{prefix}{line}")
  elif args.headers or not args.diff:
    for elf_file in args.elf_files:
      try:
        for line in read_elf(elf_file):
          sys.stdout.buffer.write(line.encode("utf-8", errors="surrogateescape") + b"\n")
      except ElfError as e:
        if str(e):
          print(f"error: {e}", file=sys.stderr)
        sys.exit(1)


if __name__ == "__main__":
  main()
