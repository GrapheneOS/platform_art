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
Reimplements "llvm-dwarfdump-19 --debug-frame" as pure standalone python tool,
which prints to stdout, but also returns the structured data using python api.

WARNING: To be used only for testing, CFI verification, and unwind experiments.
"""

from __future__ import annotations

import argparse
import copy
import enum
import functools
import io
import signal
import struct
import subprocess
import sys
import traceback
from dataclasses import dataclass
from pathlib import Path
from types import FrameType
from typing import (
  IO,
  Any,
  BinaryIO,
  Callable,
  ClassVar,
  Iterator,
  List,
  NoReturn,
  Optional,
  Tuple,
  Union,
)

from readelf import ElfError, ElfFile


class DwarfError(Exception):
  """Custom exception for DWARF parsing errors."""

  pass


class DecodingError(DwarfError):
  def __init__(self, opcode: int, remaining: bytes):
    super().__init__("Decoding error")
    self.opcode = opcode
    self.remaining = remaining


class InvalidCFIError(DwarfError):
  pass


class MissingCIEError(InvalidCFIError):
  pass


class Block(bytes):
  def __new__(cls, declared_size: int, data: bytes):
    obj = super().__new__(cls, data)
    obj.declared_size = declared_size
    return obj

  def __reduce__(self):
    return (Block, (self.declared_size, bytes(self)))


def read_leb128(f: IO[bytes], signed: bool, lenient: bool = False) -> int:
  """Reads a LEB128 encoded integer from a file-like object."""
  start_pos = f.tell()
  result = 0
  shift = 0
  while True:
    byte_val = f.read(1)
    if not byte_val:
      if lenient:
        f.seek(start_pos)
        return 0
      raise DwarfError("Unexpected EOF while reading LEB128 data.")
    byte = byte_val[0]
    result |= (byte & 0x7F) << shift
    shift += 7
    if (byte & 0x80) == 0:
      break

  if signed and (byte & 0x40):
    result |= -(1 << shift)

  return result


class Rule:
  """Represents a rule for computing the value of a register or the CFA."""

  class Base:
    pass

  @dataclass
  class DefCFA(Base):
    reg: int
    val: int
    aspace: Optional[int] = None

  @dataclass
  class DefCFAExpression(Base):
    val: bytes

  @dataclass
  class Undefined(Base):
    pass

  @dataclass
  class SameValue(Base):
    pass

  @dataclass
  class Offset(Base):
    val: int

    def __post_init__(self):
      val = self.val & 0xFFFFFFFF
      if val & 0x80000000:
        val -= 0x100000000
      self.val = val

  @dataclass
  class ValOffset(Base):
    val: int

    def __post_init__(self):
      val = self.val & 0xFFFFFFFF
      if val & 0x80000000:
        val -= 0x100000000
      self.val = val

  @dataclass
  class Register(Base):
    val: int

  @dataclass
  class Expression(Base):
    val: bytes

  @dataclass
  class ValExpression(Base):
    val: bytes

  @dataclass
  class Negate(Base):
    val: int


class Format(enum.Flag):
  """Flags to control formatting of operands."""

  DEFAULT = 0
  HEX = enum.auto()
  REG = enum.auto()
  SGN = enum.auto()
  LOC = enum.auto()
  EXPRESSION = enum.auto()
  HEX_NO_PREFIX = enum.auto()
  TYPE_REF = enum.auto()
  ADD_PLUS = enum.auto()


class Operand:
  """A class to read and dump arguments."""

  def __init__(
    self,
    read: Callable[[BinaryIO], Any],
    flags: Format = Format.DEFAULT,
    default_value: Any = 0,
    factor: int = 1,
    factor_type: str = "",
    validator: Optional[Callable[[Any], bool]] = None,
  ) -> None:
    self._read = read
    self.flags = flags
    self.default_value = default_value
    self.factor = factor
    self.factor_type = factor_type
    self.validator = validator

  def read(
    self, f: BinaryIO, _previous_operands: Optional[List[Any]] = None, lenient: bool = False
  ) -> Any:
    val = self._read(f, lenient)
    if self.validator and not self.validator(val):
      raise ValueError("Operand validation failed")
    return val


class FactoredInt(int):
  def __new__(cls, val: int, raw_val: int, factor: int, factor_type: str):
    obj = super().__new__(cls, val)
    obj.raw_val = raw_val
    obj.factor = factor
    obj.factor_type = factor_type
    return obj

  def __getnewargs__(self) -> Tuple[int, int, int, str]:
    return (int(self), self.raw_val, self.factor, self.factor_type)


def _unpack_helper(f: BinaryIO, fmt: str, size: int, lenient: bool, default: Any = 0) -> Any:
  start_pos = f.tell()
  d = f.read(size)
  if len(d) < size:
    if lenient:
      f.seek(start_pos)
      return default
    raise DwarfError("Unexpected EOF while reading DWARF data.")
  return struct.unpack(fmt, d)[0]


def U8(flags: Format = Format.HEX, factor: int = 1, factor_type: str = "") -> Operand:
  def read_u8(f, lenient=False):
    raw = _unpack_helper(f, "<B", 1, lenient)
    return FactoredInt(raw * factor, raw, factor, factor_type) if factor_type else raw * factor

  return Operand(read_u8, flags, factor=factor, factor_type=factor_type)


def S8(flags: Format = Format.SGN) -> Operand:
  return Operand(lambda f, lenient=False: _unpack_helper(f, "<b", 1, lenient), flags)


def U16(flags: Format = Format.HEX, factor: int = 1, factor_type: str = "") -> Operand:
  def read_u16(f, lenient=False):
    raw = _unpack_helper(f, "<H", 2, lenient)
    return FactoredInt(raw * factor, raw, factor, factor_type) if factor_type else raw * factor

  return Operand(read_u16, flags, factor=factor, factor_type=factor_type)


def S16(flags: Format = Format.SGN) -> Operand:
  return Operand(lambda f, lenient=False: _unpack_helper(f, "<h", 2, lenient), flags)


def U32(
  flags: Format = Format.HEX,
  factor: int = 1,
  factor_type: str = "",
  validator: Optional[Callable[[Any], bool]] = None,
) -> Operand:
  def read_u32(f, lenient=False):
    raw = _unpack_helper(f, "<I", 4, lenient)
    return FactoredInt(raw * factor, raw, factor, factor_type) if factor_type else raw * factor

  return Operand(read_u32, flags, factor=factor, factor_type=factor_type, validator=validator)


def S32(flags: Format = Format.SGN) -> Operand:
  return Operand(lambda f, lenient=False: _unpack_helper(f, "<i", 4, lenient), flags)


def U64(flags: Format = Format.HEX, validator: Optional[Callable[[Any], bool]] = None) -> Operand:
  return Operand(
    lambda f, lenient=False: _unpack_helper(f, "<Q", 8, lenient), flags, validator=validator
  )


def S64(flags: Format = Format.SGN) -> Operand:
  return Operand(lambda f, lenient=False: _unpack_helper(f, "<q", 8, lenient), flags)


def ULEB(flags: Format = Format.HEX, factor: int = 1, factor_type: str = "") -> Operand:
  def read_uleb(f, lenient=False):
    raw = read_leb128(f, signed=False, lenient=lenient)
    return FactoredInt(raw * factor, raw, factor, factor_type) if factor_type else raw * factor

  return Operand(read_uleb, flags, factor=factor, factor_type=factor_type)


def SLEB(flags: Format = Format.SGN, factor: int = 1, factor_type: str = "") -> Operand:
  def read_sleb(f, lenient=False):
    raw = read_leb128(f, signed=True, lenient=lenient)
    return FactoredInt(raw * factor, raw, factor, factor_type) if factor_type else raw * factor

  return Operand(read_sleb, flags, factor=factor, factor_type=factor_type)


def REG() -> Operand:
  return Operand(
    lambda f, lenient=False: read_leb128(f, signed=False, lenient=lenient) & 0xFFFFFFFF,
    Format.REG,
  )


def DATA(flags: Format = Format.DEFAULT, lenient: bool = False) -> Operand:
  def read_block(f: BinaryIO, runtime_lenient: bool = False) -> Block:
    sz = read_leb128(f, signed=False, lenient=runtime_lenient)
    try:
      d = f.read(sz)
    except (OverflowError, MemoryError):
      if lenient or runtime_lenient:
        return Block(sz, b"")
      raise DwarfError("Unexpected EOF while reading block")
    if not lenient and not runtime_lenient and len(d) < sz:
      raise DwarfError("Unexpected EOF while reading block")
    return Block(sz, d)

  return Operand(read_block, flags, default_value=Block(0, b""))


def CONST(
  val: Any,
  flags: Format = Format.DEFAULT,
  factor: int = 1,
  factor_type: str = "",
  raw_val: Any = None,
) -> Operand:
  def read_const(_, _lenient=False):
    return (
      FactoredInt(val, raw_val, factor, factor_type) if factor_type and raw_val is not None else val
    )

  return Operand(read_const, flags, factor=factor, factor_type=factor_type)


def ADDR(
  is64bit: bool, flags: Format = Format.HEX, validator: Optional[Callable[[Any], bool]] = None
) -> Operand:
  return U64(flags, validator=validator) if is64bit else U32(flags, validator=validator)


@dataclass
class Opcode:
  """Represents a DWARF opcode."""

  name: str
  operands: List[Operand]
  handler: Optional[Callable[..., None]] = None


def _arch_regs(d: dict[int, str]) -> dict[int, str]:
  regs = {}
  for start_reg, names in d.items():
    parts = names.split(" ")
    assert len(parts) <= 8, "Too many registers, please split them up"
    for i, name in enumerate(parts):
      regs[start_reg + i] = name.upper()
  return regs


def to_signed(val: int, is_64bit: bool) -> int:
  if val < 0:
    return val
  width = 64 if is_64bit else 32
  val = val & ((1 << width) - 1)
  mask = 1 << (width - 1)
  if val & mask:
    return val - (1 << width)
  return val


_KNOWN_EM_MAP = {
  2: ("sparc", "sparc", {ElfFile.ELFCLASS32}),
  3: ("i386", "i386", {ElfFile.ELFCLASS32, ElfFile.ELFCLASS64}),
  4: ("m68k", "m68k", {ElfFile.ELFCLASS32}),
  6: ("iamcu", "iamcu", {ElfFile.ELFCLASS32}),
  8: ("mips", "mips", {ElfFile.ELFCLASS32, ElfFile.ELFCLASS64}),
  18: ("sparc", "sparc", {ElfFile.ELFCLASS32}),
  20: ("ppc", "powerpcle", {ElfFile.ELFCLASS32}),
  21: ("ppc64", "powerpcle", {ElfFile.ELFCLASS64}),
  43: ("sparcv9", "sparc", {ElfFile.ELFCLASS64}),
  62: ("x86_64", "x86-64", {ElfFile.ELFCLASS32, ElfFile.ELFCLASS64}),
  183: ("aarch64", "littleaarch64", {ElfFile.ELFCLASS64}),
  40: ("arm", "littlearm", {ElfFile.ELFCLASS32}),
  243: ("riscv64", "littleriscv", {ElfFile.ELFCLASS32, ElfFile.ELFCLASS64}),
  247: ("bpf", "bpf", {ElfFile.ELFCLASS64}),
  251: ("ve", "ve", {ElfFile.ELFCLASS64}),
  258: ("loongarch", "loongarch", {ElfFile.ELFCLASS32, ElfFile.ELFCLASS64}),
  83: ("avr", "avr", {ElfFile.ELFCLASS32}),
  94: ("xtensa", "xtensa", {ElfFile.ELFCLASS32}),
  224: ("amdgpu", "amdgpu", {ElfFile.ELFCLASS32, ElfFile.ELFCLASS64}),
  244: ("lanai", "lanai", {ElfFile.ELFCLASS32}),
  252: ("csky", "csky", {ElfFile.ELFCLASS32}),
}


_BLACKLISTED_SEC_TYPES = {
  0,  # SHT_NULL
  2,  # SHT_SYMTAB
  3,  # SHT_STRTAB
  4,  # SHT_RELA
  5,  # SHT_HASH
  6,  # SHT_DYNAMIC
  7,  # SHT_NOTE
  8,  # SHT_NOBITS
  9,  # SHT_REL
  10,  # SHT_SHLIB
  11,  # SHT_DYNSYM
  14,  # SHT_INIT_ARRAY
  15,  # SHT_FINI_ARRAY
  16,  # SHT_PREINIT_ARRAY
  17,  # SHT_GROUP
  18,  # SHT_SYMTAB_SHNDX
}


@dataclass
class Architecture:
  """Holds architecture-specific information like register names."""

  elf_class: int
  e_machine: int
  is64bit: bool
  arch_name: str
  format_name: str
  regs: dict[int, str]
  ra_reg_num: int
  default_cfa_rule: Optional[Rule.DefCFA]
  default_rar_rule: Optional[Rule.Offset]

  @classmethod
  @functools.cache
  def _get_supported_architectures(cls) -> List[Architecture]:
    return [
      cls(
        e_machine=62,
        elf_class=ElfFile.ELFCLASS64,
        arch_name="x86_64",
        format_name="elf64-x86-64",
        is64bit=True,
        ra_reg_num=16,
        default_cfa_rule=Rule.DefCFA(7, 8),
        default_rar_rule=Rule.Offset(-8),
        regs=_arch_regs(
          {
            0: "RAX RDX RCX RBX RSI RDI RBP RSP",
            8: "R8 R9 R10 R11 R12 R13 R14 R15",
            16: "RIP",
            17: "XMM0 XMM1 XMM2 XMM3 XMM4 XMM5 XMM6 XMM7",
            25: "XMM8 XMM9 XMM10 XMM11 XMM12 XMM13 XMM14 XMM15",
            33: "ST0 ST1 ST2 ST3 ST4 ST5 ST6 ST7",
            41: "MM0 MM1 MM2 MM3 MM4 MM5 MM6 MM7",
            49: "RFLAGS ES CS SS DS FS GS",
            58: "FS_BASE GS_BASE",
            67: "XMM16 XMM17 XMM18 XMM19 XMM20 XMM21 XMM22 XMM23",
            75: "XMM24 XMM25 XMM26 XMM27 XMM28 XMM29 XMM30 XMM31",
            118: "K0 K1 K2 K3 K4 K5 K6 K7",
            130: "R16 R17 R18 R19 R20 R21 R22 R23",
            138: "R24 R25 R26 R27 R28 R29 R30 R31",
          }
        ),
      ),
      cls(
        e_machine=3,
        elf_class=ElfFile.ELFCLASS32,
        arch_name="i386",
        format_name="elf32-i386",
        is64bit=False,
        ra_reg_num=8,
        default_cfa_rule=Rule.DefCFA(4, 4),
        default_rar_rule=Rule.Offset(-4),
        regs=_arch_regs(
          {
            0: "EAX ECX EDX EBX ESP EBP ESI EDI",
            8: "EIP EFLAGS",
            11: "ST0 ST1 ST2 ST3 ST4 ST5 ST6 ST7",
            21: "XMM0 XMM1 XMM2 XMM3 XMM4 XMM5 XMM6 XMM7",
            29: "MM0 MM1 MM2 MM3 MM4 MM5 MM6 MM7",
            40: "ES CS SS DS FS GS",
            93: "k0 k1 k2 k3 k4 k5 k6 k7",
          }
        ),
      ),
      cls(
        e_machine=183,
        elf_class=ElfFile.ELFCLASS64,
        arch_name="aarch64",
        format_name="elf64-littleaarch64",
        is64bit=True,
        ra_reg_num=30,
        default_cfa_rule=Rule.DefCFA(31, 0),
        default_rar_rule=None,
        regs=_arch_regs(
          {
            0: "w0 w1 w2 w3 w4 w5 w6 w7",
            8: "w8 w9 w10 w11 w12 w13 w14 w15",
            16: "w16 w17 w18 w19 w20 w21 w22 w23",
            24: "w24 w25 w26 w27 w28 w29 w30 wsp",
            46: "vg",
            47: "ffr",
            48: "pn0 pn1 pn2 pn3 pn4 pn5 pn6 pn7",
            56: "pn8 pn9 pn10 pn11 pn12 pn13 pn14 pn15",
            64: "b0 b1 b2 b3 b4 b5 b6 b7",
            72: "b8 b9 b10 b11 b12 b13 b14 b15",
            80: "b16 b17 b18 b19 b20 b21 b22 b23",
            88: "b24 b25 b26 b27 b28 b29 b30 b31",
            96: "z0 z1 z2 z3 z4 z5 z6 z7",
            104: "z8 z9 z10 z11 z12 z13 z14 z15",
            112: "z16 z17 z18 z19 z20 z21 z22 z23",
            120: "z24 z25 z26 z27 z28 z29 z30 z31",
          }
        ),
      ),
      cls(
        e_machine=40,
        elf_class=ElfFile.ELFCLASS32,
        arch_name="arm",
        format_name="elf32-littlearm",
        is64bit=False,
        ra_reg_num=14,
        default_cfa_rule=Rule.DefCFA(13, 0),
        default_rar_rule=None,
        regs=_arch_regs(
          {
            0: "r0 r1 r2 r3 r4 r5 r6 r7",
            8: "r8 r9 r10 r11 r12 sp lr zr",
            143: "ra_auth_code",
            256: "d0 d1 d2 d3 d4 d5 d6 d7",
            264: "d8 d9 d10 d11 d12 d13 d14 d15",
            272: "d16 d17 d18 d19 d20 d21 d22 d23",
            280: "d24 d25 d26 d27 d28 d29 d30 d31",
          }
        ),
      ),
      cls(
        e_machine=243,
        elf_class=ElfFile.ELFCLASS64,
        arch_name="riscv64",
        format_name="elf64-littleriscv",
        is64bit=True,
        ra_reg_num=1,
        default_cfa_rule=Rule.DefCFA(2, 0),
        default_rar_rule=None,
        regs=_arch_regs(
          {
            0: "x0 x1 x2 x3 x4 x5 x6 x7",
            8: "x8 x9 x10 x11 x12 x13 x14 x15",
            16: "x16 x17 x18 x19 x20 x21 x22 x23",
            24: "x24 x25 x26 x27 x28 x29 x30 x31",
            32: "f0_h f1_h f2_h f3_h f4_h f5_h f6_h f7_h",
            40: "f8_h f9_h f10_h f11_h f12_h f13_h f14_h f15_h",
            48: "f16_h f17_h f18_h f19_h f20_h f21_h f22_h f23_h",
            56: "f24_h f25_h f26_h f27_h f28_h f29_h f30_h f31_h",
            96: "v0 v1 v2 v3 v4 v5 v6 v7",
            104: "v8 v9 v10 v11 v12 v13 v14 v15",
            112: "v16 v17 v18 v19 v20 v21 v22 v23",
            120: "v24 v25 v26 v27 v28 v29 v30 v31",
            7202: "vlenb",
          }
        ),
      ),
      cls(
        e_machine=247,
        elf_class=ElfFile.ELFCLASS64,
        arch_name="bpf",
        format_name="elf64-bpf",
        is64bit=True,
        ra_reg_num=11,
        default_cfa_rule=Rule.DefCFA(10, 0),
        default_rar_rule=None,
        regs=_arch_regs(
          {
            0: "w0 w1 w2 w3 w4 w5 w6 w7",
            8: "w8 w9 w10",
          }
        ),
      ),
      cls(
        e_machine=258,
        elf_class=ElfFile.ELFCLASS32,
        arch_name="loongarch32",
        format_name="elf32-loongarch",
        is64bit=False,
        ra_reg_num=1,
        default_cfa_rule=Rule.DefCFA(2, 0),
        default_rar_rule=None,
        regs=_arch_regs(
          {
            0: "r0 r1 r2 r3 r4 r5 r6 r7",
            8: "r8 r9 r10 r11 r12 r13 r14 r15",
            16: "r16 r17 r18 r19 r20 r21 r22 r23",
            24: "r24 r25 r26 r27 r28 r29 r30 r31",
            32: "f0 f1 f2 f3 f4 f5 f6 f7",
            40: "f8 f9 f10 f11 f12 f13 f14 f15",
            48: "f16 f17 f18 f19 f20 f21 f22 f23",
            56: "f24 f25 f26 f27 f28 f29 f30 f31",
          }
        ),
      ),
      cls(
        e_machine=258,
        elf_class=ElfFile.ELFCLASS64,
        arch_name="loongarch64",
        format_name="elf64-loongarch",
        is64bit=True,
        ra_reg_num=1,
        default_cfa_rule=Rule.DefCFA(2, 0),
        default_rar_rule=None,
        regs=_arch_regs(
          {
            0: "r0 r1 r2 r3 r4 r5 r6 r7",
            8: "r8 r9 r10 r11 r12 r13 r14 r15",
            16: "r16 r17 r18 r19 r20 r21 r22 r23",
            24: "r24 r25 r26 r27 r28 r29 r30 r31",
            32: "f0 f1 f2 f3 f4 f5 f6 f7",
            40: "f8 f9 f10 f11 f12 f13 f14 f15",
            48: "f16 f17 f18 f19 f20 f21 f22 f23",
            56: "f24 f25 f26 f27 f28 f29 f30 f31",
          }
        ),
      ),
      cls(
        e_machine=251,
        elf_class=ElfFile.ELFCLASS64,
        arch_name="ve",
        format_name="elf64-ve",
        is64bit=True,
        ra_reg_num=10,
        default_cfa_rule=Rule.DefCFA(11, 0),
        default_rar_rule=None,
        regs=_arch_regs(
          {
            0: "SX0 SX1 SX2 SX3 SX4 SX5 SX6 SX7",
            8: "SX8 SX9 SX10 SX11 SX12 SX13 SX14 SX15",
            16: "SX16 SX17 SX18 SX19 SX20 SX21 SX22 SX23",
            24: "SX24 SX25 SX26 SX27 SX28 SX29 SX30 SX31",
            32: "SX32 SX33 SX34 SX35 SX36 SX37 SX38 SX39",
            40: "SX40 SX41 SX42 SX43 SX44 SX45 SX46 SX47",
            48: "SX48 SX49 SX50 SX51 SX52 SX53 SX54 SX55",
            56: "SX56 SX57 SX58 SX59 SX60 SX61 SX62 SX63",
            64: "V0 V1 V2 V3 V4 V5 V6 V7",
            72: "V8 V9 V10 V11 V12 V13 V14 V15",
            80: "V16 V17 V18 V19 V20 V21 V22 V23",
            88: "V24 V25 V26 V27 V28 V29 V30 V31",
            96: "V32 V33 V34 V35 V36 V37 V38 V39",
            104: "V40 V41 V42 V43 V44 V45 V46 V47",
            112: "V48 V49 V50 V51 V52 V53 V54 V55",
            120: "V56 V57 V58 V59 V60 V61 V62 V63",
            128: "VM0 VM1 VM2 VM3 VM4 VM5 VM6 VM7",
            136: "VM8 VM9 VM10 VM11 VM12 VM13 VM14 VM15",
          }
        ),
      ),
      cls(
        e_machine=94,
        elf_class=ElfFile.ELFCLASS32,
        arch_name="xtensa",
        format_name="elf32-xtensa",
        is64bit=False,
        ra_reg_num=0,
        default_cfa_rule=Rule.DefCFA(1, 0),
        default_rar_rule=None,
        regs=_arch_regs({0: "a0 a1 a2 a3 a4 a5 a6 a7"}),
      ),
    ]

  @classmethod
  @functools.cache
  def get(cls, elf_class: int, e_machine: int) -> Architecture:
    """Returns a cached Architecture instance for the given ELF class and machine type."""
    is64bit = elf_class == ElfFile.ELFCLASS64

    # Check if this class is allowed for this machine in _KNOWN_EM_MAP
    is_class_supported = True
    if e_machine in _KNOWN_EM_MAP:
      _, _, allowed_classes = _KNOWN_EM_MAP[e_machine]
      if elf_class not in allowed_classes:
        is_class_supported = False

    # 1. Check supported architectures (with exact or mismatched elf_class)
    for arch in cls._get_supported_architectures():
      if arch.e_machine == e_machine:
        if arch.elf_class == elf_class:
          return arch
        format_base = arch.format_name.split("-", 1)[1]
        format_name = f"elf64-{format_base}" if is64bit else f"elf32-{format_base}"
        if not is_class_supported:
          format_name = "elf64-unknown" if is64bit else "elf32-unknown"
        return cls(
          elf_class=elf_class,
          e_machine=e_machine,
          is64bit=is64bit,
          arch_name=arch.arch_name,
          format_name=format_name,
          regs=arch.regs,
          ra_reg_num=arch.ra_reg_num,
          default_cfa_rule=arch.default_cfa_rule,
          default_rar_rule=arch.default_rar_rule,
        )

    # 2. Check known EM map
    if e_machine in _KNOWN_EM_MAP and is_class_supported:
      arch_name, format_base, _ = _KNOWN_EM_MAP[e_machine]
      return cls(
        elf_class=elf_class,
        e_machine=e_machine,
        is64bit=is64bit,
        arch_name=arch_name,
        format_name=f"elf64-{format_base}" if is64bit else f"elf32-{format_base}",
        regs={},
        ra_reg_num=0,
        default_cfa_rule=None,
        default_rar_rule=None,
      )

    # 3. Completely unknown machine or unsupported class
    return cls(
      elf_class=elf_class,
      e_machine=e_machine,
      is64bit=is64bit,
      arch_name="unknown",
      format_name="elf64-unknown" if is64bit else "elf32-unknown",
      regs={},
      ra_reg_num=0,
      default_cfa_rule=None,
      default_rar_rule=None,
    )

  def get_reg_name(self, reg_num: int) -> str:
    """Returns the name of a register."""
    return self.regs.get(reg_num, f"reg{reg_num}")


@dataclass
class Row:
  """Represents a single row in the CFI table, corresponding to a machine instruction."""

  loc: int
  cfa: Optional[Union[Rule.DefCFA, Rule.DefCFAExpression]]
  reg: dict


class State:
  """Represents the state of the CFI machine at a particular address."""

  def __init__(
    self,
    loc: int,
    caf: int,
    daf: int,
    rar: int,
    elf_class: int,
    e_machine: int,
    current_regs: dict,
    cfa_rule: Optional[Union[Rule.DefCFA, Rule.DefCFAExpression]] = None,
    reg_rule: Optional[dict] = None,
    initial_register_rules: Optional[dict] = None,
    state_stack: Optional[list] = None,
    rows: Optional[List[Row]] = None,
    is_cie: bool = False,
    is_invalid_cie: bool = False,
    error: Optional[Union[str, Exception]] = None,
  ) -> None:
    self.cfa = cfa_rule
    self.reg = reg_rule if reg_rule is not None else {}
    self.initial_register_rules = (
      initial_register_rules if initial_register_rules is not None else {}
    )
    self.state_stack = state_stack if state_stack is not None else []
    self.mask = 0xFFFFFFFFFFFFFFFF
    self.loc = loc & self.mask
    self.caf = caf
    self.daf = daf
    self.rar = rar
    self.elf_class = elf_class
    self.e_machine = e_machine
    self.current_regs = current_regs
    self.rows = rows if rows is not None else []
    self.pc_advanced = False
    self.has_advanced_pc = False
    self.is_cie = is_cie
    self.is_invalid_cie = is_invalid_cie
    self.error = error

  def remember_state(self) -> None:
    """Saves the current state of the CFI machine."""
    self.state_stack.append(copy.deepcopy((self.cfa, self.reg)))

  def restore_state(self) -> None:
    """Restores the last saved state of the CFI machine."""
    if self.state_stack:
      self.cfa, self.reg = self.state_stack.pop()
    else:
      self.error = InvalidCFIError(
        "DW_CFA_restore_state without a matching previous DW_CFA_remember_state"
      )

  def set_loc(self, loc: int) -> None:
    loc = loc & self.mask
    # If we are in an invalid CIE, LLVM's loc is garbage (uninitialized stack),
    # which is typically huge, causing set_loc to fail. We emulate this by
    # forcing failure.
    if self.is_invalid_cie or self.is_cie or loc <= self.loc:
      raise InvalidCFIError(
        f"DW_CFA_set_loc with address {loc:#x} which must be greater than "
        f"the current row address {self.loc:#x}"
      )
    self.loc = loc
    self.pc_advanced = True
    self.has_advanced_pc = True

  def advance_loc(self, val: int) -> None:
    if self.caf == 0:
      raise InvalidCFIError("op[0] has type OT_FactoredCodeOffset but code alignment is zero")
    if val == 0:
      return
    self.loc = (self.loc + val) & self.mask
    self.pc_advanced = True
    self.has_advanced_pc = True

  def def_cfa(self, reg: int, val: int, aspace: Optional[int] = None) -> None:
    if aspace is not None:
      aspace = aspace & 0xFFFFFFFF
    self.cfa = Rule.DefCFA(reg, to_signed(val, self.elf_class == ElfFile.ELFCLASS64), aspace)

  def def_cfa_register(self, reg: int) -> None:
    if isinstance(self.cfa, Rule.DefCFA):
      self.cfa.reg = reg
    elif isinstance(self.cfa, Rule.DefCFAExpression):
      self.cfa = Rule.DefCFA(reg, 0, None)
    elif self.cfa is None:
      self.cfa = Rule.DefCFA(reg, 0)
    else:
      self.error = DwarfError("DW_CFA_def_cfa_register found when CFA rule was not RegPlusOffset")

  def def_cfa_offset(self, val: int) -> None:
    if isinstance(self.cfa, Rule.DefCFA):
      self.cfa.val = to_signed(val, self.elf_class == ElfFile.ELFCLASS64)
    else:
      self.error = DwarfError("DW_CFA_def_cfa_offset found when CFA rule was not RegPlusOffset")

  def def_cfa_expression(self, expr: bytes) -> None:
    self.cfa = Rule.DefCFAExpression(expr)

  def def_cfa_sf(self, reg: int, val: int, aspace: Optional[int] = None) -> None:
    if self.daf == 0:
      raise InvalidCFIError("op has type OT_FactoredDataOffset but data alignment is zero")
    self.def_cfa(reg, val, aspace)

  def def_cfa_offset_sf(self, val: int) -> None:
    if self.daf == 0:
      raise InvalidCFIError("op has type OT_FactoredDataOffset but data alignment is zero")
    self.def_cfa_offset(val)

  def set_rule(self, reg: int, rule: Rule.Base) -> None:
    if isinstance(rule, (Rule.Offset, Rule.ValOffset)) and self.daf == 0:
      raise InvalidCFIError("op has type OT_FactoredDataOffset but data alignment is zero")
    self.reg[reg] = rule

  def restore_rule(self, reg: int, opcode_name: str = "DW_CFA_restore") -> None:
    if self.is_cie:
      self.error = DwarfError(f"{opcode_name} encountered while parsing a CIE")
      return
    if reg in self.initial_register_rules:
      self.reg[reg] = self.initial_register_rules[reg]
    else:
      self.reg.pop(reg, None)

  def negate_ra_state(self) -> None:
    arch_name = Architecture.get(self.elf_class, self.e_machine).arch_name
    if arch_name != "aarch64":
      raise InvalidCFIError(f"DW_CFA opcode 0x2d is not supported for architecture {arch_name}")
    current_val = self.reg.get(34)
    new_val = 1
    if isinstance(current_val, Rule.Negate):
      new_val = 1 - current_val.val
    self.reg[34] = Rule.Negate(new_val)


@functools.cache
def _create_expression_opcodes(is64bit: bool, debug_info_size: int) -> dict[int, Opcode]:
  opcodes = {
    0x03: Opcode("DW_OP_addr", [ADDR(is64bit)]),
    0x06: Opcode("DW_OP_deref", []),
    0x08: Opcode("DW_OP_const1u", [U8()]),
    0x09: Opcode("DW_OP_const1s", [S8()]),
    0x0A: Opcode("DW_OP_const2u", [U16()]),
    0x0B: Opcode("DW_OP_const2s", [S16()]),
    0x0C: Opcode("DW_OP_const4u", [U32()]),
    0x0D: Opcode("DW_OP_const4s", [S32()]),
    0x0E: Opcode("DW_OP_const8u", [U64()]),
    0x0F: Opcode("DW_OP_const8s", [S64()]),
    0x10: Opcode("DW_OP_constu", [ULEB()]),
    0x11: Opcode("DW_OP_consts", [SLEB()]),
    0x12: Opcode("DW_OP_dup", []),
    0x13: Opcode("DW_OP_drop", []),
    0x14: Opcode("DW_OP_over", []),
    0x15: Opcode("DW_OP_pick", [U8()]),
    0x16: Opcode("DW_OP_swap", []),
    0x17: Opcode("DW_OP_rot", []),
    0x18: Opcode("DW_OP_xderef", []),
    0x19: Opcode("DW_OP_abs", []),
    0x1A: Opcode("DW_OP_and", []),
    0x1B: Opcode("DW_OP_div", []),
    0x1C: Opcode("DW_OP_minus", []),
    0x1D: Opcode("DW_OP_mod", []),
    0x1E: Opcode("DW_OP_mul", []),
    0x1F: Opcode("DW_OP_neg", []),
    0x20: Opcode("DW_OP_not", []),
    0x21: Opcode("DW_OP_or", []),
    0x22: Opcode("DW_OP_plus", []),
    0x23: Opcode("DW_OP_plus_uconst", [ULEB()]),
    0x24: Opcode("DW_OP_shl", []),
    0x25: Opcode("DW_OP_shr", []),
    0x26: Opcode("DW_OP_shra", []),
    0x27: Opcode("DW_OP_xor", []),
    0x28: Opcode("DW_OP_bra", [S16()]),
    0x29: Opcode("DW_OP_eq", []),
    0x2A: Opcode("DW_OP_ge", []),
    0x2B: Opcode("DW_OP_gt", []),
    0x2C: Opcode("DW_OP_le", []),
    0x2D: Opcode("DW_OP_lt", []),
    0x2E: Opcode("DW_OP_ne", []),
    0x2F: Opcode("DW_OP_skip", [S16()]),
    0x90: Opcode("DW_OP_regx", [REG()]),
    0x91: Opcode("DW_OP_fbreg", [SLEB()]),
    0x92: Opcode("DW_OP_bregx", [REG(), SLEB()]),
    0x93: Opcode("DW_OP_piece", [ULEB()]),
    0x94: Opcode("DW_OP_deref_size", [U8()]),
    0x95: Opcode("DW_OP_xderef_size", [U8()]),
    0x96: Opcode("DW_OP_nop", []),
    0x97: Opcode("DW_OP_push_object_address", []),
    0x98: Opcode("DW_OP_call2", [U16()]),
    0x99: Opcode("DW_OP_call4", [U32()]),
    0x9A: Opcode("DW_OP_call_ref", [ADDR(is64bit)]),
    0x9B: Opcode("DW_OP_form_tls_address", []),
    0x9C: Opcode("DW_OP_call_frame_cfa", []),
    0x9D: Opcode("DW_OP_bit_piece", [ULEB(), ULEB()]),
    0x9E: Opcode("DW_OP_implicit_value", [ULEB(), DATA(lenient=True)]),
    0x9F: Opcode("DW_OP_stack_value", []),
    0xA0: Opcode(
      "DW_OP_implicit_pointer",
      [ADDR(is64bit, Format.DEFAULT, validator=lambda v: 0 <= v < debug_info_size), SLEB()],
    ),
    0xA1: Opcode("DW_OP_addrx", [ULEB()]),
    0xA2: Opcode("DW_OP_constx", [ULEB()]),
    0xA3: Opcode("DW_OP_entry_value", [ULEB()]),
    0xA5: Opcode("DW_OP_regval_type", [REG(), ULEB(Format.TYPE_REF)]),
    0xA6: Opcode("DW_OP_deref_type", [U8(), ULEB()]),
    0xA8: Opcode("DW_OP_convert", [ULEB()]),
    0xA9: Opcode("DW_OP_reinterpret", [ULEB()]),
    0xE0: Opcode("DW_OP_GNU_push_tls_address", []),
    0xF2: Opcode(
      "DW_OP_GNU_implicit_pointer",
      [ADDR(is64bit, Format.DEFAULT, validator=lambda v: 0 <= v < debug_info_size), SLEB()],
    ),
    0xF3: Opcode("DW_OP_GNU_entry_value", [ULEB()]),
    0xFB: Opcode("DW_OP_GNU_addr_index", [ULEB()]),
    0xFC: Opcode("DW_OP_GNU_const_index", [ULEB()]),
  }
  for i in range(32):
    opcodes[0x30 + i] = Opcode(f"DW_OP_lit{i}", [])
    opcodes[0x50 + i] = Opcode(f"DW_OP_reg{i}", [CONST(i, Format.REG)])
    opcodes[0x70 + i] = Opcode(f"DW_OP_breg{i}", [CONST(i, Format.REG), SLEB()])
  return opcodes


@functools.cache
def _create_instruction_opcodes(arch_name: str, is64bit: bool, caf: int, daf: int) -> dict:
  """Creates a dictionary of CFI opcodes for a given architecture."""

  opcodes = {
    0x00: Opcode(
      "DW_CFA_nop",
      [],
    ),
    0x01: Opcode(
      "DW_CFA_set_loc",
      [ADDR(is64bit, Format.HEX_NO_PREFIX)],
      lambda s, loc: s.set_loc(loc),
    ),
    0x02: Opcode(
      "DW_CFA_advance_loc1",
      [U8(Format.LOC, factor=caf, factor_type="code")],
      lambda s, val: s.advance_loc(val),
    ),
    0x03: Opcode(
      "DW_CFA_advance_loc2",
      [U16(Format.LOC, factor=caf, factor_type="code")],
      lambda s, val: s.advance_loc(val),
    ),
    0x04: Opcode(
      "DW_CFA_advance_loc4",
      [U32(Format.LOC, factor=caf, factor_type="code")],
      lambda s, val: s.advance_loc(val),
    ),
    0x05: Opcode(
      "DW_CFA_offset_extended",
      [REG(), ULEB(Format.DEFAULT, factor=daf, factor_type="data")],
      lambda s, reg, offset: s.set_rule(reg, Rule.Offset(offset)),
    ),
    0x06: Opcode(
      "DW_CFA_restore_extended",
      [REG()],
      lambda s, reg: s.restore_rule(reg, "DW_CFA_restore_extended"),
    ),
    0x07: Opcode(
      "DW_CFA_undefined",
      [REG()],
      lambda s, reg: s.set_rule(reg, Rule.Undefined()),
    ),
    0x08: Opcode(
      "DW_CFA_same_value",
      [REG()],
      lambda s, reg: s.set_rule(reg, Rule.SameValue()),
    ),
    0x09: Opcode(
      "DW_CFA_register",
      [REG(), REG()],
      lambda s, r1, r2: s.set_rule(r1, Rule.Register(r2)),
    ),
    0x0A: Opcode(
      "DW_CFA_remember_state",
      [],
      lambda s: s.remember_state(),
    ),
    0x0B: Opcode(
      "DW_CFA_restore_state",
      [],
      lambda s: s.restore_state(),
    ),
    0x0C: Opcode(
      "DW_CFA_def_cfa",
      [REG(), ULEB(Format.ADD_PLUS)],
      lambda s, reg, val: s.def_cfa(reg, val),
    ),
    0x0D: Opcode(
      "DW_CFA_def_cfa_register",
      [REG()],
      lambda s, reg: s.def_cfa_register(reg),
    ),
    0x0E: Opcode(
      "DW_CFA_def_cfa_offset",
      [ULEB(Format.ADD_PLUS)],
      lambda s, val: s.def_cfa_offset(val),
    ),
    0x0F: Opcode(
      "DW_CFA_def_cfa_expression",
      [DATA(Format.EXPRESSION)],
      lambda s, expr: s.def_cfa_expression(expr),
    ),
    0x10: Opcode(
      "DW_CFA_expression",
      [REG(), DATA(Format.EXPRESSION)],
      lambda s, reg, expr: s.set_rule(reg, Rule.Expression(expr)),
    ),
    0x11: Opcode(
      "DW_CFA_offset_extended_sf",
      [REG(), SLEB(Format.DEFAULT, factor=daf, factor_type="data")],
      lambda s, reg, offset: s.set_rule(reg, Rule.Offset(offset)),
    ),
    0x12: Opcode(
      "DW_CFA_def_cfa_sf",
      [REG(), SLEB(factor=daf, factor_type="data")],
      lambda s, reg, val: s.def_cfa_sf(reg, val),
    ),
    0x13: Opcode(
      "DW_CFA_def_cfa_offset_sf",
      [SLEB(factor=daf, factor_type="data")],
      lambda s, val: s.def_cfa_offset_sf(val),
    ),
    0x14: Opcode(
      "DW_CFA_val_offset",
      [REG(), ULEB(Format.DEFAULT, factor=daf, factor_type="data")],
      lambda s, reg, val: s.set_rule(reg, Rule.ValOffset(val)),
    ),
    0x15: Opcode(
      "DW_CFA_val_offset_sf",
      [REG(), SLEB(Format.DEFAULT, factor=daf, factor_type="data")],
      lambda s, reg, val: s.set_rule(reg, Rule.ValOffset(val)),
    ),
    0x16: Opcode(
      "DW_CFA_val_expression",
      [REG(), DATA(Format.EXPRESSION)],
      lambda s, reg, expr: s.set_rule(reg, Rule.ValExpression(expr)),
    ),
    0x2D: Opcode(
      "DW_CFA_AARCH64_negate_ra_state",
      [],
      lambda s: s.negate_ra_state(),
    ),
    0x2E: Opcode(
      "DW_CFA_GNU_args_size" if arch_name in ("i386", "x86_64", "iamcu") else "",
      [ULEB(Format.ADD_PLUS)],
      lambda _s, _val: None,
    ),
    0x30: Opcode(
      "DW_CFA_LLVM_def_aspace_cfa",
      [REG(), ULEB(), ULEB()],
      lambda s, reg, val, aspace: s.def_cfa(reg, val, aspace),
    ),
    0x31: Opcode(
      "DW_CFA_LLVM_def_aspace_cfa_sf",
      [REG(), SLEB(factor=daf, factor_type="data"), ULEB()],
      lambda s, reg, val, aspace: s.def_cfa_sf(reg, val, aspace),
    ),
  }
  for i in range(64):
    opcodes[0x40 | i] = Opcode(
      "DW_CFA_advance_loc",
      [CONST(i * caf, Format.LOC, factor=caf, factor_type="code", raw_val=i)],
      lambda s, val: s.advance_loc(val),
    )
    opcodes[0x80 | i] = Opcode(
      "DW_CFA_offset",
      [CONST(i, Format.REG), ULEB(Format.DEFAULT, factor=daf, factor_type="data")],
      lambda s, reg, offset: s.set_rule(reg, Rule.Offset(offset)),
    )
    opcodes[0xC0 | i] = Opcode(
      "DW_CFA_restore",
      [CONST(i, Format.REG)],
      lambda s, reg: s.restore_rule(reg, "DW_CFA_restore"),
    )
  return opcodes


def _read_opcodes_generic(
  opcodes: dict,
  data: IO[bytes],
  instructions_len: int,
  abort_on_unknown: bool = False,
  expression_mode: bool = False,
) -> Iterator[Tuple[Opcode, List[Any], int]]:
  while data.tell() < instructions_len:
    start_pos = data.tell()
    byte = data.read(1)
    if not byte:
      break
    opcode_val = byte[0]
    opcode = opcodes.get(opcode_val)
    if not opcode:
      if abort_on_unknown:
        raise DwarfError(f"invalid extended CFI opcode 0x{opcode_val:02x}")
      if expression_mode:
        remaining = data.read(instructions_len - data.tell())
        raise DecodingError(opcode_val, remaining)
      yield Opcode(f"Unknown opcode: {opcode_val:02x}", []), [], 1
      continue

    operands = []
    for op_def in opcode.operands:
      try:
        val = op_def.read(data, operands, lenient=expression_mode)
      except (ValueError, DwarfError, struct.error, IndexError, KeyError):
        if expression_mode:
          data.seek(start_pos + 1)
          remaining = data.read(instructions_len - (start_pos + 1))
          raise DecodingError(opcode_val, remaining)
        else:
          raise
      operands.append(val)
    yield opcode, operands, data.tell() - start_pos


@dataclass
class ElfInfo:
  elf_header: Any
  elf_class: int
  e_machine: int
  section_header: Any


@dataclass
class ParsingContext:
  frame_section: bytes
  offset: int
  entry_offset: int
  length: int
  cie_offset_or_id: int
  cies: dict
  is_eh_frame: bool
  elf_info: ElfInfo
  record_offset: Optional[int] = None
  is_64bit_dwarf: bool = False


class CIE:
  """Represents a Common Information Entry in the DWARF debug frame."""

  def __init__(self, context: ParsingContext, dwarf_frame_parser: DwarfFrameParser) -> None:
    self.dwarf_frame_parser = dwarf_frame_parser
    self.context = context
    self.parse_error = None
    self.is_invalid = False

    if context.length == 0:
      self.caf = 0
      self.daf = 0
      self.rar = 0
      self.initial_rules = {}
      self.initial_cfa_rule = dwarf_frame_parser.arch_info.default_cfa_rule
      self.cfi_context_for_rules = State(
        loc=0,
        caf=0,
        daf=0,
        rar=0,
        elf_class=context.elf_info.elf_class,
        e_machine=context.elf_info.e_machine,
        current_regs=dwarf_frame_parser.arch_info.regs,
      )
      self.aug = ""
      self.aug_data = {}
      self.version = 0
      self.address_size = 8 if context.elf_info.elf_class == ElfFile.ELFCLASS64 else 4
      self.segment_selector_size = 0
      self.instructions = b""
      context.cies[context.entry_offset] = self
      return

    cie_offset = context.entry_offset
    # Defaults in case of error
    self.caf = 1
    self.daf = -8 if context.elf_info.elf_class == ElfFile.ELFCLASS64 else -4
    self.rar = dwarf_frame_parser.arch_info.ra_reg_num
    self.initial_rules = {}
    self.initial_cfa_rule = dwarf_frame_parser.arch_info.default_cfa_rule
    self.cfi_context_for_rules = None
    self.aug = ""
    self.aug_data = {}
    self.version = 1
    self.address_size = 8 if context.elf_info.elf_class == ElfFile.ELFCLASS64 else 4
    self.segment_selector_size = 0
    self.instructions = b""
    self.is_invalid = False

    try:
      cie_header = dwarf_frame_parser._read_cie_header(context)
    except (DwarfError, IndexError, ValueError, struct.error, AssertionError, KeyError) as e:
      self.parse_error = e
      self.is_invalid = True
      context.cies[cie_offset] = self
      return

    try:
      aug_data_offset = cie_header.offset
      aug_data_reader = io.BytesIO(context.frame_section)
      aug_data_reader.seek(aug_data_offset)
      section_addr = context.elf_info.section_header.sh_addr if context.is_eh_frame else 0
      aug_data = dwarf_frame_parser.read_augmentation_data(
        aug_data_reader, cie_header.augmentation, section_addr
      )
      offset = aug_data_reader.tell()
    except (DwarfError, IndexError, ValueError, struct.error, AssertionError, KeyError) as e:
      self.parse_error = e
      self.is_invalid = True
      context.cies[cie_offset] = self
      return

    self.caf = cie_header.code_alignment_factor
    self.daf = cie_header.data_alignment_factor
    self.rar = cie_header.return_address_register
    self.aug = cie_header.augmentation
    self.aug_data = aug_data
    self.version = cie_header.version
    self.address_size = cie_header.address_size
    self.segment_selector_size = cie_header.segment_selector_size

    instructions_start = offset
    claimed_end = context.entry_offset + context.length + (12 if context.is_64bit_dwarf else 4)
    instructions_end = min(claimed_end, len(context.frame_section))
    if instructions_start > instructions_end:
      self.parse_error = InvalidCFIError(
        f"parsing entry instructions at 0x{context.entry_offset:x} failed"
      )
      self.is_invalid = True
      context.cies[cie_offset] = self
      return
    self.instructions = context.frame_section[instructions_start:instructions_end]

    cfi_state = State(
      loc=0,
      caf=self.caf,
      daf=self.daf,
      rar=self.rar,
      elf_class=context.elf_info.elf_class,
      e_machine=context.elf_info.e_machine,
      current_regs=dwarf_frame_parser.arch_info.regs,
      is_cie=True,
      is_invalid_cie=self.is_invalid,
    )
    try:
      dwarf_frame_parser._read_cfi_instructions(cfi_state, io.BytesIO(self.instructions), 0)
      if cfi_state.error:
        self.cfi_error = InvalidCFIError(
          f"decoding the CIE opcodes into rows failed\nerror: {cfi_state.error}"
        )
        self.is_invalid = True
      elif claimed_end > len(context.frame_section):
        raise DwarfError("unexpected end of data")
    except InvalidCFIError as e:
      self.cfi_error = e
      self.is_invalid = True
    except (DwarfError, IndexError, ValueError, struct.error, AssertionError, KeyError) as e:
      self.parse_error = e
      self.is_invalid = True

    self.cfi_context_for_rules = cfi_state
    self.initial_rules = cfi_state.reg
    self.initial_cfa_rule = cfi_state.cfa
    context.cies[cie_offset] = self


class FDE:
  """Represents a Frame Descriptor Entry in the DWARF debug frame."""

  def __init__(
    self, context: ParsingContext, cie: CIE, dwarf_frame_parser: DwarfFrameParser
  ) -> None:
    self.context = context
    self.cie = cie
    self.dwarf_frame_parser = dwarf_frame_parser
    self.cie_pointer = 0
    self.parse_error = None

    # Defaults
    self.initial_location = 0
    self.address_range = 0
    self.fde_offset = 0
    self.fde_encoding = 0
    self.augmentation_data = b""
    self.lsda_address = None
    self.instructions = b""
    self.cfi_state = None
    self.instructions_offset = 0

    try:
      initial_location, address_range, fde_offset, fde_encoding = (
        dwarf_frame_parser._read_fde_header(context, cie)
      )
      augmentation_data, lsda_address, fde_offset = dwarf_frame_parser._read_fde_augmentation(
        context, cie, fde_offset
      )

      self.initial_location = initial_location
      self.address_range = address_range
      self.fde_offset = fde_offset
      self.fde_encoding = fde_encoding
      self.augmentation_data = augmentation_data
      self.lsda_address = lsda_address
    except InvalidCFIError as e:
      self.parse_error = e
      return
    except (DwarfError, IndexError, ValueError, struct.error, AssertionError, KeyError) as e:
      self.parse_error = e
      return

    try:
      # Read and process FDE instructions
      claimed_end = context.entry_offset + context.length + (12 if context.is_64bit_dwarf else 4)
      instructions_end = min(claimed_end, len(context.frame_section))
      if fde_offset > instructions_end:
        raise DwarfError(f"parsing entry instructions at 0x{context.entry_offset:x} failed")
      instructions = context.frame_section[fde_offset:instructions_end]
      self.instructions = instructions

      cfi_state = dwarf_frame_parser.create_cfi_state(
        cie, context.elf_info.elf_class, context.elf_info.e_machine, initial_location
      )
      dwarf_frame_parser._read_cfi_instructions(cfi_state, io.BytesIO(self.instructions), 0)
      if cfi_state.error:
        self.cfi_error = InvalidCFIError(
          f"decoding the FDE opcodes into rows failed\nerror: {cfi_state.error}"
        )
      elif claimed_end > len(context.frame_section):
        raise DwarfError("unexpected end of data")
      self.cfi_state = cfi_state
    except InvalidCFIError as e:
      self.cfi_error = e
    except (DwarfError, IndexError, ValueError, struct.error, AssertionError, KeyError) as e:
      self.parse_error = e


def _is_valid_fde_encoding(encoding: int) -> bool:
  if encoding == 0xFF:
    return True
  base = encoding & 0x0F
  if base not in (0x00, 0x01, 0x02, 0x03, 0x04, 0x09, 0x0A, 0x0B, 0x0C, 0x0F):
    return False
  app = encoding & 0x70
  if app not in (0x00, 0x10):
    return False
  return True


class DwarfFrameParser:
  """Parses the .debug_frame and .eh_frame sections."""

  def _find_section_header(self, name: str) -> Optional[Any]:
    clean_name = name.lstrip("._")
    last_match = None
    for header in self.elf_file.section_headers:
      try:
        h_name = self.elf_file.get_section_name(header, strict=True)
      except ElfError:
        h_name = ""
      h_name_clean = h_name.lstrip("._")
      if h_name_clean == clean_name:
        last_match = header
    return last_match

  def __init__(
    self, name: str, is_eh_frame: bool, elf_file: ElfFile, arch_info: Architecture
  ) -> None:
    """Initializes the DwarfFrameParser instance."""
    self.name = name
    self.is_eh_frame = is_eh_frame
    self.elf_file = elf_file
    self.arch_info = arch_info

    self.section_header = self._find_section_header(name)

    self.data = None
    if self.section_header:
      for h in self.elf_file.section_headers:
        if h.sh_type in (4, 9) and h.sh_info >= self.elf_file.shnum:
          raise ElfError(f"invalid section index: {h.sh_info}")
      try:
        raw_data = self.elf_file.read_section(self.section_header)
      except ElfError:
        self.section_header = None
        raw_data = None

      if raw_data is not None:
        if self.section_header.sh_flags & 0x800:  # SHF_COMPRESSED
          try:
            self.data = self.elf_file.decompress_section(self.section_header, raw_data)
          except ElfError as e:
            raise DwarfError("failed to decompress ''") from e
        else:
          self.data = raw_data

    self.cies: dict[int, CIE] = {}

  def read(self) -> Iterator[Union[CIE, FDE]]:
    """Reads the frame section and yields the parsed output."""
    if self.data:
      yield from self._read_frame_section(
        self.data, self.elf_file.elf_header, self.elf_file.elf_class
      )

  def _parse_frame_entry(
    self, frame_section: bytes, offset: int, elf_header: Any, elf_class: int
  ) -> Tuple[Optional[Union[CIE, FDE]], int, bool]:
    entry_offset = offset
    length_bytes = frame_section[offset : offset + 4]
    if not length_bytes:
      return None, len(frame_section), False
    if len(length_bytes) < 4:
      length = 0
      offset = len(frame_section)
    else:
      length = int.from_bytes(length_bytes, "little")
      if 0xFFFFFFF0 <= length <= 0xFFFFFFFE:
        length = 0
      else:
        offset += 4

    elf_info = ElfInfo(
      elf_header,
      elf_class,
      elf_header.e_machine,
      self.section_header,
    )
    context = ParsingContext(
      frame_section,
      offset,
      entry_offset,
      length,
      0,
      self.cies,
      self.is_eh_frame,
      elf_info,
    )

    return self._read_frame_entry(context)

  def _read_frame_section(
    self, frame_section: bytes, elf_header: Any, elf_class: int
  ) -> Iterator[Union[CIE, FDE]]:
    offset = 0
    self.cies = {}
    entries = []

    while offset < len(frame_section):
      entry, offset, abort = self._parse_frame_entry(frame_section, offset, elf_header, elf_class)
      if abort:
        return
      if entry:
        entries.append(entry)
        if getattr(entry, "is_zero_terminator", False) or getattr(entry, "is_terminator", False):
          break

    yield from entries

  def _parse_entry_length_and_type(self, context: ParsingContext) -> Tuple[int, bool, int]:
    is_64bit_dwarf = context.length == 0xFFFFFFFF
    if is_64bit_dwarf:
      if context.offset + 8 > len(context.frame_section):
        raise DwarfError("Unexpected EOF while reading DWARF data.")
      length = int.from_bytes(context.frame_section[context.offset : context.offset + 8], "little")
      context.offset += 8
      addr_size = 8
    else:
      length = context.length
      addr_size = 4
    return length, is_64bit_dwarf, addr_size

  def _read_frame_entry(
    self, context: ParsingContext
  ) -> Tuple[Optional[Union[CIE, FDE]], int, bool]:
    length, is_64bit_dwarf, addr_size = self._parse_entry_length_and_type(context)
    context.is_64bit_dwarf = is_64bit_dwarf

    entry_header_size = 12 if is_64bit_dwarf else 4

    if length == 0:
      context.length = length
      context.cie_offset_or_id = 0xFFFFFFFFFFFFFFFF if is_64bit_dwarf else 0xFFFFFFFF
      cie = CIE(context, self)
      cie.is_terminator = True
      if context.is_eh_frame:
        cie.is_zero_terminator = True
      else:
        cie.parse_error = None
      next_offset = min(context.entry_offset + entry_header_size, len(context.frame_section))
      return cie, next_offset, False

    context.length = length
    if context.entry_offset + entry_header_size + length > len(context.frame_section):
      raise DwarfError("unexpected end of data")
    context.record_offset = context.offset

    if context.offset + addr_size > len(context.frame_section):
      raise DwarfError("Unexpected EOF while reading DWARF data.")

    is_cie, cie_offset_or_id = self._read_cie_or_fde_identifier(context, addr_size)
    context.cie_offset_or_id = cie_offset_or_id

    entry: Optional[Union[CIE, FDE]] = None
    if is_cie:
      entry = self._read_cie(context)
    else:
      if context.is_eh_frame:
        cie_pointer = context.record_offset - cie_offset_or_id
      else:
        cie_pointer = cie_offset_or_id

      cie = self.cies.get(cie_pointer)
      if cie is None:
        if context.is_eh_frame:
          raise MissingCIEError(
            f"parsing FDE data at 0x{context.entry_offset:x} failed due to missing CIE"
          )

      entry = self._read_fde(context)

    if entry and getattr(entry, "parse_error", None):
      raise entry.parse_error

    new_offset = context.entry_offset + length + (12 if is_64bit_dwarf else 4)
    return entry, new_offset, False

  def _read_cie_or_fde_identifier(
    self, context: ParsingContext, addr_size: int
  ) -> Tuple[bool, int]:
    if context.is_eh_frame:
      cie_offset_or_id = int.from_bytes(
        context.frame_section[context.offset : context.offset + 4], "little"
      )
      is_cie = cie_offset_or_id == 0
      context.offset += 4
    else:
      cie_offset_or_id = int.from_bytes(
        context.frame_section[context.offset : context.offset + addr_size], "little"
      )
      is_cie = cie_offset_or_id == (2 ** (addr_size * 8) - 1)
      context.offset += addr_size
    return is_cie, cie_offset_or_id

  def _read_cie(self, context: ParsingContext) -> CIE:
    cie = CIE(context, self)
    return cie

  def _read_fde(self, context: ParsingContext) -> Optional[FDE]:
    cie_offset_or_id = context.cie_offset_or_id
    is_eh_frame = context.is_eh_frame
    record_offset = context.record_offset
    if record_offset is None:
      return None

    if is_eh_frame:
      cie_pointer = record_offset - cie_offset_or_id
    else:
      cie_pointer = cie_offset_or_id

    cie = self.cies.get(cie_pointer)
    if cie is None:
      raise MissingCIEError(
        f"parsing FDE data at 0x{context.entry_offset:x} failed due to missing CIE"
      )

    fde = FDE(context, cie, self)
    fde.cie_pointer = cie_pointer
    return fde

  def _read_fde_augmentation(
    self, context: ParsingContext, cie: CIE, fde_offset: int
  ) -> Tuple[bytes, Optional[int], int]:
    f = io.BytesIO(context.frame_section)
    f.seek(fde_offset)
    augmentation_data = b""
    lsda_address = None
    if "z" in cie.aug:
      aug_len = read_leb128(f, signed=False)
      aug_data_start_offset = f.tell()
      instructions_end = (
        context.entry_offset + context.length + (12 if context.is_64bit_dwarf else 4)
      )
      remaining_fde_bytes = instructions_end - aug_data_start_offset
      remaining_section_bytes = len(context.frame_section) - aug_data_start_offset
      if aug_len > min(remaining_fde_bytes, remaining_section_bytes):
        raise DwarfError("Unexpected EOF while reading DWARF data.")
      augmentation_data = f.read(aug_len)
      if len(augmentation_data) < aug_len:
        raise DwarfError("Unexpected EOF while reading DWARF data.")
      if "L" in cie.aug:
        lsda_encoding = cie.aug_data.get("lsda_encoding")
        if lsda_encoding is None:
          raise InvalidCFIError(f"parsing augmentation data at 0x{context.entry_offset:x} failed")
        lsda_reader = io.BytesIO(augmentation_data)
        section_addr = context.elf_info.section_header.sh_addr if context.is_eh_frame else 0
        lsda_address = self.read_encoded_val(
          lsda_reader, lsda_encoding, section_addr + aug_data_start_offset
        )
        if lsda_reader.tell() != aug_len:
          raise InvalidCFIError(f"parsing augmentation data at 0x{context.entry_offset:x} failed")
      elif aug_len != 0:
        raise InvalidCFIError(f"parsing augmentation data at 0x{context.entry_offset:x} failed")
    return augmentation_data, lsda_address, f.tell()

  def _read_fde_header(self, context: ParsingContext, cie: CIE) -> Tuple[int, int, int, int]:
    f = io.BytesIO(context.frame_section)
    f.seek(context.offset)
    fde_encoding = cie.aug_data.get("fde_encoding", 0x00)
    if not _is_valid_fde_encoding(fde_encoding):
      return 0, 0, context.offset, fde_encoding

    section_addr = 0
    if context.is_eh_frame:
      section_addr = context.elf_info.section_header.sh_addr
    initial_location, _ = self.read_encoded_val_and_size(f, fde_encoding, section_addr)
    range_encoding = fde_encoding & 0x0F
    address_range, _ = self.read_encoded_val_and_size(f, range_encoding)
    return initial_location, address_range, f.tell(), fde_encoding

  class CIEHeader:
    def __init__(self, context: ParsingContext) -> None:
      f = io.BytesIO(context.frame_section)
      f.seek(context.offset)
      self.version = f.read(1)[0]
      augmentation = b""
      while True:
        char = f.read(1)
        if char == b"\0":
          break
        augmentation += char
      try:
        self.augmentation = augmentation.decode("ascii")
      except UnicodeDecodeError as e:
        raise DwarfError("unknown augmentation character") from e
      self.address_size = 8 if context.elf_info.elf_class == ElfFile.ELFCLASS64 else 4
      self.segment_selector_size = 0
      if self.version >= 4:
        self.address_size = f.read(1)[0]
        self.segment_selector_size = f.read(1)[0]
      self.code_alignment_factor = read_leb128(f, signed=False)
      self.data_alignment_factor = to_signed(read_leb128(f, signed=True) & 0xFFFFFFFF, False)
      if self.version in {1, 3}:
        self.return_address_register = f.read(1)[0]
      else:
        self.return_address_register = to_signed(read_leb128(f, signed=False) & 0xFFFFFFFF, False)
      self.offset = f.tell()

  def _read_cie_header(self, context: ParsingContext) -> CIEHeader:
    return self.CIEHeader(context)

  def create_cfi_state(
    self, cie: CIE, elf_class: int, e_machine: int, initial_location: int
  ) -> State:
    initial_fde_cfa_rule = copy.deepcopy(cie.initial_cfa_rule)
    context_cfa_rule = copy.deepcopy(cie.initial_cfa_rule)

    final_cie_loc = cie.cfi_context_for_rules.loc if cie.cfi_context_for_rules else 0
    state_loc = (initial_location + final_cie_loc) & 0xFFFFFFFFFFFFFFFF

    rows = []
    if cie.cfi_context_for_rules and cie.cfi_context_for_rules.rows:
      for row in cie.cfi_context_for_rules.rows:
        rows.append(
          Row(
            loc=(row.loc + initial_location) & 0xFFFFFFFFFFFFFFFF,
            cfa=copy.deepcopy(row.cfa),
            reg=row.reg.copy(),
          )
        )
    else:
      rows = [
        Row(
          loc=initial_location,
          cfa=initial_fde_cfa_rule,
          reg=cie.initial_rules.copy(),
        )
      ]

    cfi_state = State(
      loc=state_loc,
      caf=cie.caf,
      daf=cie.daf,
      rar=cie.rar,
      elf_class=elf_class,
      e_machine=e_machine,
      current_regs=self.arch_info.regs,
      cfa_rule=context_cfa_rule,
      reg_rule=cie.initial_rules.copy(),
      initial_register_rules=cie.initial_rules.copy(),
      rows=rows,
      error=cie.cfi_context_for_rules.error if cie.cfi_context_for_rules else None,
    )
    cfi_state.has_advanced_pc = len(rows) > 1
    return cfi_state

  def _read_cfi_instructions(self, state: State, instructions: IO[bytes], offset: int) -> None:
    instructions.seek(0, io.SEEK_END)
    instructions_len = instructions.tell()
    instructions.seek(offset)

    if not state.rows:
      initial_row = Row(
        loc=state.loc,
        cfa=copy.deepcopy(state.cfa),
        reg=state.reg.copy(),
      )
      state.rows.append(initial_row)

    CFI_OPCODES = _create_instruction_opcodes(
      self.arch_info.arch_name, self.arch_info.is64bit, state.caf, state.daf
    )
    for instruction, operands, _ in _read_opcodes_generic(
      CFI_OPCODES, instructions, instructions_len, abort_on_unknown=True
    ):
      try:
        if instruction.handler:
          instruction.handler(state, *operands)
      except InvalidCFIError as e:
        if not state.error:
          state.error = str(e)

      new_row = Row(
        loc=state.loc,
        cfa=copy.deepcopy(state.cfa),
        reg=state.reg.copy(),
      )
      if state.pc_advanced:
        state.rows.append(new_row)
        state.pc_advanced = False
      else:
        state.rows[-1] = new_row

  def read_encoded_val_and_size(
    self, f: IO[bytes], encoding: int, section_addr: int = 0
  ) -> Tuple[int, int]:
    start_pos = f.tell()
    val = self.read_encoded_val(f, encoding, section_addr)
    end_pos = f.tell()
    return val, end_pos - start_pos

  _DATA_FORMAT_READERS: ClassVar[dict[int, Callable[[IO[bytes]], int]]] = {
    0x01: lambda f: read_leb128(f, signed=False),
    0x02: lambda f: struct.unpack("<H", f.read(2))[0],
    0x03: lambda f: struct.unpack("<I", f.read(4))[0],
    0x04: lambda f: struct.unpack("<Q", f.read(8))[0],
    0x09: lambda f: read_leb128(f, signed=True),
    0x0A: lambda f: struct.unpack("<h", f.read(2))[0],
    0x0B: lambda f: struct.unpack("<i", f.read(4))[0],
    0x0C: lambda f: struct.unpack("<q", f.read(8))[0],
  }

  def read_encoded_val(self, f: IO[bytes], encoding: int, section_addr: int = 0) -> int:
    start_pos = f.tell()
    if encoding == 0x00:  # DW_EH_PE_absptr
      size = 8 if self.elf_file.elf_class == ElfFile.ELFCLASS64 else 4
      val = struct.unpack("<Q" if size == 8 else "<I", f.read(size))[0]
    else:
      application = encoding & 0x70
      data_format = encoding & 0x0F

      reader = self._DATA_FORMAT_READERS.get(data_format)
      if not reader:
        print(f"Unimplemented data format: {data_format:x} in encoding {encoding:x}")
        return 0

      val = reader(f)

      if application == 0x10:  # pcrel
        val += section_addr + start_pos

    return val & 0xFFFFFFFFFFFFFFFF

  def _read_aug_data_char(self, reader: IO[bytes], aug_char: str, section_addr: int = 0) -> dict:
    if aug_char == "P":
      encoding = reader.read(1)[0]
      return {
        "personality_encoding": encoding,
        "personality_routine": self.read_encoded_val(reader, encoding, section_addr),
      }
    elif aug_char == "L":
      encoding = reader.read(1)[0]
      return {"lsda_encoding": encoding}
    elif aug_char == "R":
      encoding = reader.read(1)[0]
      return {"fde_encoding": encoding}
    return {}

  def read_augmentation_data(self, f: IO[bytes], augmentation: str, section_addr: int = 0) -> dict:
    """Reads augmentation data from a file-like object."""
    aug_data = {}
    if self.is_eh_frame:
      for i, char in enumerate(augmentation):
        if char not in {"L", "P", "R", "S", "z"}:
          raise DwarfError("unknown augmentation character")
        if char == "z" and i != 0:
          raise DwarfError("'z' must be the first character")

    if not augmentation:
      return aug_data

    if "z" in augmentation:
      aug_len = read_leb128(f, signed=False)
      aug_data["len"] = aug_len
      aug_data_start_offset = f.tell()
      aug_data_bytes = f.read(aug_len)
      if len(aug_data_bytes) < aug_len:
        raise DwarfError("Unexpected EOF while reading DWARF data.")
      aug_data["data"] = aug_data_bytes
      aug_data_reader = io.BytesIO(aug_data_bytes)
      for char in augmentation:
        if char == "z":
          continue
        aug_data.update(
          self._read_aug_data_char(aug_data_reader, char, section_addr + aug_data_start_offset)
        )
      if aug_data_reader.tell() != aug_len:
        raise DwarfError("parsing augmentation data failed")
    return aug_data


def read_dwarf(elf_filename: str) -> Iterator[str]:
  """Reads an ELF file and yields a string for each line of the dwarfdump."""

  with Path(elf_filename).open("rb") as f:
    yield from DwarfDump.from_file(elf_filename, f)


class DwarfDump:
  """Dumps DWARF debug frame information from an ELF file."""

  @classmethod
  def from_file(cls, elf_filename: str, f: BinaryIO) -> Iterator[str]:
    elf_file = ElfFile(f)
    arch_info = Architecture.get(elf_file.elf_class, elf_file.elf_header.e_machine)
    dwarf_dump = cls(elf_file, arch_info)
    yield from dwarf_dump.dump(elf_filename)

  def __init__(self, elf_file: ElfFile, arch_info: Architecture) -> None:
    self.elf_file = elf_file
    self.arch_info = arch_info
    self.code_alignment_factor: Optional[int] = None
    self.data_alignment_factor: Optional[int] = None
    self.had_errors = False
    self.first_error = None

    debug_info_sec = None
    for h in self.elf_file.section_headers:
      try:
        sec_name = self.elf_file.get_section_name(h, strict=True)
      except ElfError:
        sec_name = ""
      if sec_name == ".debug_info":
        debug_info_sec = h
    self.debug_info_size = debug_info_sec.sh_size if debug_info_sec else 0

  def dump_expression(self, expr: bytes) -> str:
    if not expr:
      return "<empty>"
    instructions = io.BytesIO(expr)
    instructions_len = len(expr)
    res = ""
    # LLVM prints DW_OP_entry_value sub-expressions by flattening them into the main
    # expression stream and tracking the size to insert parentheses. We emulate this
    # behavior to match LLVM's output formatting.
    EntryValExprSize = 0
    EntryValStartOffset = 0
    current_offset = 0
    try:
      for opcode, operands, size in _read_opcodes_generic(
        _create_expression_opcodes(self.arch_info.is64bit, self.debug_info_size),
        instructions,
        instructions_len,
        expression_mode=True,
      ):
        current_offset += size

        if res and not res.endswith("("):
          res += ", "

        op_str = self.dump_dw_op_opcode(opcode, *operands)
        res += op_str

        if opcode.name in ("DW_OP_entry_value", "DW_OP_GNU_entry_value"):
          res += "("
          EntryValExprSize = operands[0]
          EntryValStartOffset = current_offset
          continue

        if EntryValExprSize > 0:
          # LLVM Math Bug Emulation:
          # In LLVM's DWARFExpression::print, the remaining size of the entry value
          # is decremented by (current_op_end_offset - entry_value_start_offset).
          # Since EntryValExprSize is modified in place but EntryValStartOffset is NOT
          # updated to the current offset, this subtracts the *total accumulated size*
          # since the start of the block at each step, instead of just the current op's
          # size. This causes it to close the parenthesis prematurely on mutated or
          # truncated files. We replicate this bug to guarantee output parity.
          EntryValExprSize -= current_offset - EntryValStartOffset
          if EntryValExprSize == 0:
            res += ")"
      return res
    except DecodingError as e:
      hex_bytes = [e.opcode, *list(e.remaining)]
      hex_str = " ".join(f"{b:02x}" for b in hex_bytes)
      if res and not res.endswith("("):
        res += ", "
      res += f"<decoding error> {hex_str}"
      return res

  def dump_dw_op_opcode(self, instr: Opcode, *operands: Any) -> str:
    if instr.name in ("DW_OP_entry_value", "DW_OP_GNU_entry_value"):
      return instr.name

    if instr.name == "DW_OP_regval_type":
      reg_num = operands[0]
      type_offset = operands[1]
      if reg_num in self.arch_info.regs:
        reg_name = self.arch_info.get_reg_name(reg_num)
        return f"DW_OP_regval_type {reg_name} <base_type ref: {type_offset:#x}>"
      return f"DW_OP_regval_type {reg_num:#x} {type_offset:#x}"

    if instr.name == "DW_OP_bregx":
      reg_num = operands[0]
      offset = operands[1]
      if reg_num in self.arch_info.regs:
        return f"DW_OP_bregx {self.arch_info.get_reg_name(reg_num)}{offset:+}"
      return f"DW_OP_bregx {reg_num:#x} {offset:+}"

    if instr.name.startswith("DW_OP_breg"):
      reg_num = operands[0]
      offset = operands[1]
      if reg_num in self.arch_info.regs:
        return f"{instr.name} {self.arch_info.get_reg_name(reg_num)}{offset:+}"
      return f"{instr.name} {offset:+}"

    if instr.name == "DW_OP_regx":
      reg_num = operands[0]
      if reg_num in self.arch_info.regs:
        return f"DW_OP_regx {self.arch_info.get_reg_name(reg_num)}"
      return f"DW_OP_regx {reg_num:#x}"

    if instr.name.startswith("DW_OP_reg") and instr.name[9:].isdigit():
      reg_num = operands[0]
      if reg_num in self.arch_info.regs:
        return f"{instr.name} {self.arch_info.get_reg_name(reg_num)}"
      return instr.name

    op_str_parts = []
    for i, op in enumerate(operands):
      op_def = instr.operands[i]
      if Format.REG in op_def.flags:
        op_str_parts.append(self.arch_info.get_reg_name(op))
      elif Format.HEX in op_def.flags:
        op_str_parts.append(f"{op:#x}")
      elif Format.TYPE_REF in op_def.flags:
        op_str_parts.append(f"<base_type ref: {op:#x}>")
      elif Format.ADD_PLUS in op_def.flags:
        op_str_parts.append(f"+{op}")
      elif Format.SGN in op_def.flags:
        op_str_parts.append(f"{op:+}")
      elif isinstance(op, bytes):
        op_str_parts.append(" ".join(f"{b:#x}" for b in op))
      else:
        op_str_parts.append(str(op))

    if instr.name.startswith("DW_OP_breg"):
      op_str = f"{op_str_parts[0]}{op_str_parts[1]}"
    else:
      op_str = " ".join(op_str_parts)

    if op_str:
      return f"{instr.name} {op_str}"
    return instr.name

  def dump_cfi_instruction(
    self, state: State, instruction: Opcode, loc_before_op: int, *operands: Any
  ) -> str:
    """Dumps a single CFI instruction."""
    if instruction.name == "DW_CFA_LLVM_def_aspace_cfa":
      reg = self.arch_info.get_reg_name(operands[0])
      offset = operands[1]
      aspace = operands[2]
      offset_str = f"+{offset}"
      return f"  DW_CFA_LLVM_def_aspace_cfa: {reg} {offset_str} in addrspace{aspace}"

    if instruction.name == "DW_CFA_LLVM_def_aspace_cfa_sf":
      reg = self.arch_info.get_reg_name(operands[0])
      offset = operands[1]
      aspace = operands[2]
      offset_str = f"{offset}"
      return f"  DW_CFA_LLVM_def_aspace_cfa_sf: {reg} {offset_str} in addrspace{aspace}"

    op_str_parts = []
    for i, op in enumerate(operands):
      op_def = instruction.operands[i]
      val = op

      text = ""
      # Exclusive formats
      if isinstance(val, FactoredInt) and val.factor == 0 and val.factor_type:
        text = f" {val.raw_val}*{val.factor_type}_alignment_factor"
      elif op_def.flags & Format.HEX:
        text = f" {val:#x}"
      elif op_def.flags & Format.HEX_NO_PREFIX:
        text = f" {val:x}"
      elif op_def.flags & Format.EXPRESSION:
        text = f" {self.dump_expression(val)}"
      elif op_def.flags & Format.LOC:
        delta = val
        if state.is_cie:
          text = f" {delta}"
        else:
          addr = loc_before_op + delta
          mask = 0xFFFFFFFFFFFFFFFF if (self.arch_info.is64bit or addr > 0xFFFFFFFF) else 0xFFFFFFFF
          text = f" {delta} to {addr & mask:#x}"
      elif op_def.flags & Format.REG:
        reg_name = self.arch_info.get_reg_name(val)
        text = f" {reg_name}"
      elif op_def.flags & Format.ADD_PLUS:
        signed_val = to_signed(val, self.arch_info.is64bit)
        if signed_val < 0:
          text = f" {signed_val}"
        else:
          text = f" +{val}"
      elif op_def.flags & Format.SGN:
        signed_val = to_signed(val, self.arch_info.is64bit)
        if signed_val == 0:
          text = " 0"
        else:
          text = f" {signed_val:+}"
      else:
        text = f" {val}"

      op_str_parts.append(text)

    op_str = "".join(op_str_parts)
    if op_str:
      return f"  {instruction.name}:{op_str}"
    return f"  {instruction.name}:"

  def dump_fde_header(
    self,
    context: ParsingContext,
    cie_pointer: Union[int, str],
    initial_location: int,
    address_range: int,
    augmentation_data: bytes,
    cie_aug: str,
    lsda_address: Optional[int] = None,
  ) -> Iterator[str]:
    cie_ptr_str = f"{cie_pointer:08x}" if isinstance(cie_pointer, int) else str(cie_pointer)
    len_width = 16 if context.is_64bit_dwarf else 8
    cie_id_width = 16 if context.is_64bit_dwarf and not context.is_eh_frame else 8
    start_pc = initial_location & 0xFFFFFFFFFFFFFFFF
    end_pc = (initial_location + address_range) & 0xFFFFFFFFFFFFFFFF
    entry_off = context.entry_offset
    length = context.length
    cie_id_or_off = context.cie_offset_or_id
    yield (
      f"{entry_off:08x} {length:0{len_width}x} {cie_id_or_off:0{cie_id_width}x} FDE "
      f"cie={cie_ptr_str} pc={start_pc:08x}...{end_pc:08x}"
    )
    yield f"  Format:       DWARF{64 if context.is_64bit_dwarf else 32}"
    if lsda_address is not None:
      yield f"  LSDA Address: {(lsda_address & 0xFFFFFFFFFFFFFFFF):016x}"
    elif "z" in cie_aug and augmentation_data:
      yield f"  Augmentation data:     {' '.join(f'{b:02X}' for b in augmentation_data)}"

  def dump_cie_info(
    self,
    context: ParsingContext,
    version: int,
    augmentation: str,
    address_size: int,
    segment_selector_size: int,
  ) -> Iterator[str]:
    len_width = 16 if context.is_64bit_dwarf else 8
    cie_id_width = 16 if context.is_64bit_dwarf and not context.is_eh_frame else 8
    cie_id = 0
    if not context.is_eh_frame:
      cie_id = 0xFFFFFFFFFFFFFFFF if context.is_64bit_dwarf else 0xFFFFFFFF
    entry_off = context.entry_offset
    length = context.length
    yield f"{entry_off:08x} {length:0{len_width}x} {cie_id:0{cie_id_width}x} CIE"
    yield f"  Format:                DWARF{64 if context.is_64bit_dwarf else 32}"
    if context.is_eh_frame and version != 1:
      yield "WARNING: unsupported CIE version"
    yield f"  Version:               {version}"
    yield f'  Augmentation:          "{augmentation}"'

    if version >= 4:
      yield f"  Address size:          {address_size}"
      yield f"  Segment desc size:     {segment_selector_size}"
    cie = context.cies[context.entry_offset]
    yield f"  Code alignment factor: {cie.caf & 0xFFFFFFFF}"
    yield f"  Data alignment factor: {cie.daf}"
    yield f"  Return address column: {cie.rar}"
    if "P" in augmentation:
      pr_val = cie.aug_data["personality_routine"]
      yield f"  Personality Address: {(pr_val & 0xFFFFFFFFFFFFFFFF):016x}"
    if "z" in augmentation and cie.aug_data.get("data", b""):
      aug_bytes = " ".join(f"{b:02X}" for b in cie.aug_data.get("data", b""))
      yield f"  Augmentation data:     {aug_bytes}"
    yield ""

  def format_cfi_row(self, row: Row) -> str:
    summary_parts = []
    rule_strings = self.dump_register_rules(row.reg)

    if row.cfa:
      if isinstance(row.cfa, Rule.DefCFA):
        reg_name = self.arch_info.get_reg_name(row.cfa.reg)
        cfa_str = f"CFA={reg_name}"
        if row.cfa.val or row.cfa.aspace is not None:
          cfa_str += f"{row.cfa.val:+}"
        if row.cfa.aspace is not None:
          cfa_str += f" in addrspace{row.cfa.aspace}"
        summary_parts.append(cfa_str)
      elif isinstance(row.cfa, Rule.DefCFAExpression):
        expr_str = self.dump_expression(row.cfa.val)
        summary_parts.append(f"CFA={expr_str}")
    else:
      summary_parts.append("CFA=unspecified")

    if rule_strings:
      summary_parts.append(", ".join(rule_strings))

    return ": ".join(summary_parts)

  def dump_cfi_summary_for_cie(self, cfi_state: State, is_invalid: bool = False) -> Iterator[str]:
    if cfi_state is None or is_invalid:
      return
    for i, row in enumerate(cfi_state.rows):
      rule_strings = self.dump_register_rules(row.reg)
      has_info = bool(row.cfa) or bool(rule_strings)
      if not cfi_state.has_advanced_pc and not has_info:
        continue
      row_str = self.format_cfi_row(row)
      yield f"  {row_str}"

  def dump_cfi_summary(self, cfi_state: State) -> Iterator[str]:
    rows_to_dump = cfi_state.rows
    if len(rows_to_dump) > 1:
      last_row = rows_to_dump[-1]
      is_empty = last_row.cfa is None and not last_row.reg
      if is_empty:
        rows_to_dump = rows_to_dump[:-1]

    for i, row in enumerate(rows_to_dump):
      if not cfi_state.has_advanced_pc and row.cfa is None and not row.reg:
        continue
      row_str = self.format_cfi_row(row)
      yield f"  {(row.loc & 0xFFFFFFFFFFFFFFFF):#x}: {row_str}"

  def dump_register_rules(self, rules: dict) -> List[str]:
    """Formats register rules into a list of strings."""
    rule_strings = []

    def format_expression(rule_val: bytes) -> str:
      return self.dump_expression(rule_val)

    rule_formatters = {
      Rule.Offset: lambda r: f"[CFA{r.val:+}]".replace("+0", ""),
      Rule.SameValue: lambda _: "same",
      Rule.Undefined: lambda _: "undefined",
      Rule.Register: lambda r: self.arch_info.get_reg_name(r.val),
      Rule.Expression: lambda r: f"[{format_expression(r.val)}]",
      Rule.ValExpression: lambda r: format_expression(r.val),
      Rule.ValOffset: lambda r: f"CFA{r.val:+}".replace("+0", ""),
      Rule.Negate: lambda r: str(r.val),
    }

    for reg, rule in sorted(rules.items()):
      rule_str = rule_formatters.get(type(rule), lambda _: "")(rule)
      if rule_str:
        reg_name = self.arch_info.get_reg_name(reg)
        rule_strings.append(f"{reg_name}={rule_str}")

    return rule_strings

  def _dump_section_entries(self, entries: List[Union[CIE, FDE]]) -> Iterator[str]:
    first = True
    for entry in entries:
      try:
        gen = None
        if isinstance(entry, CIE):
          self.code_alignment_factor = entry.caf
          self.data_alignment_factor = entry.daf
          gen = self.dump_cie(entry)
        elif isinstance(entry, FDE):
          gen = self.dump_fde(entry)
        if gen:
          for line in gen:
            if first:
              yield ""
              first = False
            yield line
      except (
        InvalidCFIError,
        DwarfError,
        IndexError,
        ValueError,
        struct.error,
        AssertionError,
        KeyError,
      ) as e:
        if not first:
          yield ""
        if str(e):
          print(f"error: {e}", file=sys.stderr)

  def dump(self, elf_filename: str) -> Iterator[str]:
    file_header = f"{elf_filename}:\tfile format {self.arch_info.format_name}"

    yield file_header
    yield ""

    yield ".debug_frame contents:"
    debug_frame_entries = []
    debug_frame_init_error = None
    debug_frame_parse_error = None
    debug_frame_parser = None
    try:
      debug_frame_parser = DwarfFrameParser(".debug_frame", False, self.elf_file, self.arch_info)
    except (
      DwarfError,
      ElfError,
      IndexError,
      ValueError,
      struct.error,
      AssertionError,
      KeyError,
    ) as e:
      debug_frame_init_error = e

    if debug_frame_init_error:
      print(f"error: {debug_frame_init_error}", file=sys.stderr)
      self.had_errors = True
      yield ""
    elif debug_frame_parser and debug_frame_parser.section_header:
      try:
        for entry in debug_frame_parser.read():
          debug_frame_entries.append(entry)
      except (
        DwarfError,
        ElfError,
        IndexError,
        ValueError,
        struct.error,
        AssertionError,
        KeyError,
      ) as e:
        debug_frame_parse_error = e
        debug_frame_entries.clear()

      if debug_frame_entries:
        yield from self._dump_section_entries(debug_frame_entries)
      else:
        yield ""

      if debug_frame_parse_error:
        print(f"error: {debug_frame_parse_error}", file=sys.stderr)
        self.had_errors = True
    else:
      yield ""

    yield ""

    yield ".eh_frame contents:"
    eh_frame_entries = []
    eh_frame_init_error = None
    eh_frame_parse_error = None
    eh_frame_parser = None
    try:
      eh_frame_parser = DwarfFrameParser(".eh_frame", True, self.elf_file, self.arch_info)
    except (
      DwarfError,
      ElfError,
      IndexError,
      ValueError,
      struct.error,
      AssertionError,
      KeyError,
    ) as e:
      eh_frame_init_error = e

    if eh_frame_init_error:
      print(f"error: {eh_frame_init_error}", file=sys.stderr)
      yield ""
    elif eh_frame_parser and eh_frame_parser.section_header:
      try:
        for entry in eh_frame_parser.read():
          eh_frame_entries.append(entry)
      except (
        DwarfError,
        ElfError,
        IndexError,
        ValueError,
        struct.error,
        AssertionError,
        KeyError,
      ) as e:
        eh_frame_parse_error = e
        eh_frame_entries.clear()

      if eh_frame_entries:
        yield from self._dump_section_entries(eh_frame_entries)
      else:
        yield ""

      if eh_frame_parse_error:
        print(f"error: {eh_frame_parse_error}", file=sys.stderr)
    else:
      yield ""

  def dump_cie(self, cie: CIE) -> Iterator[str]:
    if getattr(cie, "is_zero_terminator", False):
      yield f"{cie.context.entry_offset:08x} ZERO terminator"
      return

    if getattr(cie, "parse_error", None):
      raise cie.parse_error

    yield from self.dump_cie_info(
      cie.context, cie.version, cie.aug, cie.address_size, cie.segment_selector_size
    )

    state_for_dump = State(
      loc=0,
      caf=cie.caf,
      daf=cie.daf,
      rar=cie.rar,
      elf_class=cie.context.elf_info.elf_class,
      e_machine=cie.context.elf_info.e_machine,
      current_regs=self.arch_info.regs,
      is_cie=True,
    )

    instructions = io.BytesIO(cie.instructions)
    instructions_len = len(cie.instructions)
    CFI_OPCODES = _create_instruction_opcodes(
      self.arch_info.arch_name, self.arch_info.is64bit, state_for_dump.caf, state_for_dump.daf
    )
    for instruction, operands, _ in _read_opcodes_generic(
      CFI_OPCODES, instructions, instructions_len, abort_on_unknown=True
    ):
      current_loc = state_for_dump.loc
      text = self.dump_cfi_instruction(state_for_dump, instruction, current_loc, *operands)
      if text:
        yield text
      if instruction.handler:
        try:
          instruction.handler(state_for_dump, *operands)
        except InvalidCFIError:
          pass

    yield ""  # Always yield "" after instructions

    if getattr(cie, "cfi_error", None):
      raise cie.cfi_error

    yield from self.dump_cfi_summary_for_cie(cie.cfi_context_for_rules, cie.is_invalid)
    yield ""

  def dump_fde(self, fde: FDE) -> Iterator[str]:
    if getattr(fde, "parse_error", None):
      raise fde.parse_error

    cie_ptr = fde.cie_pointer
    yield from self.dump_fde_header(
      fde.context,
      cie_ptr,
      fde.initial_location,
      fde.address_range,
      fde.augmentation_data,
      fde.cie.aug,
      fde.lsda_address,
    )

    state_for_dump = fde.dwarf_frame_parser.create_cfi_state(
      fde.cie,
      fde.context.elf_info.elf_class,
      fde.context.elf_info.e_machine,
      fde.initial_location,
    )
    state_for_dump.rows = []

    instructions = io.BytesIO(fde.instructions)
    instructions_len = len(fde.instructions)
    if not fde.instructions:
      yield ""
    else:
      CFI_OPCODES = _create_instruction_opcodes(
        self.arch_info.arch_name,
        self.arch_info.is64bit,
        state_for_dump.caf,
        state_for_dump.daf,
      )
      dump_loc = fde.initial_location
      for instruction, operands, _ in _read_opcodes_generic(
        CFI_OPCODES, instructions, instructions_len, abort_on_unknown=True
      ):
        loc_before = state_for_dump.loc
        text = self.dump_cfi_instruction(state_for_dump, instruction, dump_loc, *operands)
        if text:
          yield text
        if instruction.handler:
          try:
            instruction.handler(state_for_dump, *operands)
          except InvalidCFIError:
            pass
        if instruction.name == "DW_CFA_set_loc":
          dump_loc = operands[0]
        else:
          loc_after = state_for_dump.loc
          dump_loc += loc_after - loc_before
      yield ""

    if getattr(fde.cie, "is_invalid", False) and not getattr(fde, "cfi_error", None):
      raise InvalidCFIError(f"parsing entry instructions at 0x{fde.context.entry_offset:x} failed")

    if getattr(fde, "cfi_error", None):
      raise fde.cfi_error

    if not getattr(fde.cie, "is_invalid", False):
      yield from self.dump_cfi_summary(fde.cfi_state)
    yield ""  # Always yield "" at the end (matching line 183 in LLVM)

  @staticmethod
  def compare_output(
    llvm_lines: List[str], dwarfdump_lines: List[str]
  ) -> Optional[Tuple[List[str], List[str], int]]:
    if llvm_lines == dwarfdump_lines:
      return None

    first_diff = -1
    for i, (line1, line2) in enumerate(zip(llvm_lines, dwarfdump_lines)):
      if line1 != line2:
        first_diff = i
        break

    if first_diff == -1 and len(llvm_lines) != len(dwarfdump_lines):
      first_diff = min(len(llvm_lines), len(dwarfdump_lines))

    if first_diff == -1:
      return None

    CONTEXT = 4
    start = max(0, first_diff - CONTEXT)
    end = first_diff + CONTEXT + 1

    expected_context = llvm_lines[start:end]
    actual_context = dwarfdump_lines[start:end]
    diff_index_in_context = first_diff - start

    return expected_context, actual_context, diff_index_in_context


def _backtrace_handler(signum: int, frame: Optional[FrameType]) -> NoReturn:
  """Signal handler to print a backtrace on timeout."""
  print(f"Received signal {signum}, printing backtrace:", file=sys.stderr)
  traceback.print_stack(frame, file=sys.stderr)
  sys.exit(1)


def main() -> None:
  """Parses arguments and runs the dwarfdump."""
  signal.signal(signal.SIGALRM, _backtrace_handler)
  parser = argparse.ArgumentParser(
    description="Dump DWARF debug frame information from an ELF file."
  )
  parser.add_argument("elf_files", nargs="+", help="Path to the ELF file(s).")
  parser.add_argument("--diff", action="store_true", help="Compare output with llvm-dwarfdump.")
  args = parser.parse_args()

  if args.diff:
    for elf_file in args.elf_files:
      # Run llvm-dwarfdump
      try:
        llvm_output = subprocess.check_output(
          ["llvm-dwarfdump-19", "--debug-frame", elf_file],
          text=True,
          stderr=subprocess.PIPE,
        )
      except FileNotFoundError:
        print("llvm-dwarfdump-19 not found")
        return
      except subprocess.CalledProcessError as e:
        print(f"llvm-dwarfdump-19 failed for {elf_file}: {e.stderr}")
        return

      # Run our dwarfdump.py
      dwarfdump_output_lines = list(read_dwarf(elf_file))

      mismatch = DwarfDump.compare_output(
        llvm_output.splitlines(),
        dwarfdump_output_lines,
      )
      if not mismatch:
        print("OK")
        return

      if mismatch:
        expected, actual, diff_index = mismatch
        print(f"=== llvm-dwarfdump output for {elf_file} ===")
        for i, line in enumerate(expected):
          prefix = "->" if i == diff_index else "  "
          print(f"{prefix}{line}")
        print(f"=== dwarfdump.py output for {elf_file} ===")
        for i, line in enumerate(actual):
          prefix = "->" if i == diff_index else "  "
          print(f"{prefix}{line}")
        return
  else:
    for elf_file in args.elf_files:
      try:
        for line in read_dwarf(elf_file):
          print(line)
      except (DwarfError, ElfError) as e:
        if str(e):
          print(f"error: {e}", file=sys.stderr)
        sys.exit(1)


if __name__ == "__main__":
  main()
