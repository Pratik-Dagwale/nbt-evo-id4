"""Cross-compile one freestanding Win32 C file on x86-64 Debian 13.

Use a full Windows toolchain for general applications. This fallback supports
only fixed-size stack frames, integer arguments and explicit Win32 declarations.
GCC's long remains 64-bit. Use int32_t or uint32_t for Win32 LONG and DWORD.
Requires Python 3, gcc, libllvm19 and binutils with the i386pep linker target.
"""
import argparse
import ctypes as c
from ctypes.util import find_library
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory


def assemble(src, dest):
    """Assemble x64 instructions as COFF using LLVM's public C API."""
    lib = c.CDLL(find_library("LLVM-19") or "libLLVM.so.19.1")
    P, S, I = c.c_void_p, c.c_char_p, c.c_int

    def fn(name, *args, result=None):
        f = getattr(lib, "LLVM" + name)
        f.argtypes, f.restype = args, result
        return f

    for name in ("TargetInfo", "Target", "TargetMC", "AsmPrinter", "AsmParser"):
        fn("InitializeX86" + name)()
    triple = b"x86_64-pc-windows-msvc"
    target, error = P(), S()
    if fn("GetTargetFromTriple", S, P, P, result=I)(triple, c.byref(target), c.byref(error)):
        raise RuntimeError(error.value)
    machine = fn("CreateTargetMachine", P, S, S, S, I, I, I, result=P)(
        target, triple, b"generic", b"", 0, 0, 0)
    module = fn("ModuleCreateWithName", S, result=P)(b"win32")
    fn("SetTarget", P, S)(module, triple)
    fn("SetModuleInlineAsm2", P, S, c.c_size_t)(module, src, len(src))
    if fn("TargetMachineEmitToFile", P, P, S, I, P, result=I)(
            machine, module, bytes(dest), 1, c.byref(error)):
        raise RuntimeError(error.value)
    fn("DisposeModule", P)(module)
    fn("DisposeTargetMachine", P)(machine)


def coff(text):
    """Map GCC section directives and simple fixed stack frames to COFF/SEH."""
    prologue = False
    for row in text.splitlines():
        line = row.strip().removesuffix("@PLT")
        match = re.match(r"\.type\s+([\w.$]+),\s*@function$", line)
        if match:
            yield ".seh_proc " + match.group(1)
            continue
        if line == ".cfi_startproc":
            prologue = True
            continue
        if line == ".cfi_endproc":
            yield ".seh_endproc"
            continue
        if line.startswith((".cfi_", ".type", ".size", ".local", ".file", ".section\t.note")):
            continue
        push = re.fullmatch(r"pushq\s+(%r\w+)", line)
        reserve = re.fullmatch(r"subq\s+\$(\d+),\s*%rsp", line)
        if push or reserve:
            if not prologue:
                raise ValueError("Unsupported non-prologue stack change: " + line)
            yield line
            yield (".seh_pushreg " + push[1]) if push else (".seh_stackalloc " + reserve[1])
            continue
        if prologue:
            yield ".seh_endprologue"
            prologue = False
        if line.startswith(".section"):
            sec = line.split()[1].split(",")[0]
            if sec.startswith((".rodata", ".data.rel.ro")):
                line = '.section .rdata,"dr"'
            elif sec.startswith(".data"):
                line = ".data"
            else:
                raise ValueError("unexpected section " + sec)
        elif line.startswith(".comm"):
            name, size, align = line.split()[1].split(",")
            line = f".pushsection .bss\n.balign {align}\n{name}:\n.zero {size}\n.popsection"
        yield line


def imports(path):
    """Emit one import descriptor per DLL, with matching name and address tables."""
    for idx, line in enumerate(path.read_text().splitlines()):
        parts = line.split("#")[0].split()
        if not parts:
            continue
        dll, *symbols = parts
        if not re.fullmatch(r"[a-zA-Z0-9_-]+\.dll", dll, re.I) or not symbols:
            raise ValueError(f"Invalid import line {idx + 1}")
        for name in symbols:
            if not re.fullmatch(r"\w+", name, re.ASCII):
                raise ValueError(f"Invalid import {name}")
        yield f'.section .idata$2,"dr"\n.rva ilt{idx}\n.quad 0\n.rva dll{idx},iat{idx}'
        for section, prefix in ((4, "ilt"), (5, "iat")):
            yield f'.section .idata${section},"dw"\n{prefix}{idx}:'
            for sym in symbols:
                if section == 5:
                    yield f'__imp_{sym}:'
                yield f'.rva hint_{sym}\n.long 0'
            yield '.quad 0'
        yield f'.section .idata$6,"dr"\ndll{idx}:\n.asciz "{dll}"'
        for sym in symbols:
            yield f'.balign 2\nhint_{sym}:\n.short 0\n.asciz "{sym}"'
        yield '.text'
        for sym in symbols:
            yield f'{sym}:\njmp *__imp_{sym}(%rip)'


def build():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("imports", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    with TemporaryDirectory() as tmp:
        obj = Path(tmp) / "app.obj"
        asm = subprocess.check_output([
            "gcc", "-std=c11", "-Wall", "-Wextra", "-Werror=stack-usage=3072", "-Os",
            "-m64", "-mabi=ms", "-maccumulate-outgoing-args", "-fshort-wchar",
            "-mno-red-zone", "-ffreestanding", "-fno-stack-protector",
            "-D_WIN32", "-D_WIN64", "-DEVO_CROSS", "-fasynchronous-unwind-tables", "-fno-ident",
            "-fpie", "-fno-schedule-insns", "-fno-schedule-insns2", "-fno-shrink-wrap",
            "-fno-shrink-wrap-separate", "-mno-sse", "-mno-mmx", "-fomit-frame-pointer",
            "-fno-jump-tables", "-fno-optimize-sibling-calls", "-S",
            str(args.source), "-o", "-"], text=True)
        lines = [*coff(asm), *imports(args.imports), ""]
        assemble("\n".join(lines).encode(), obj)
        subprocess.run(["ld", "-mi386pep", "--subsystem", "windows", "--no-insert-timestamp",
                        "--fatal-warnings", "--dynamicbase", "--high-entropy-va", "--nxcompat", "-e", "start",
                        "-s", "-o", args.output, obj], check=True)


if __name__ == "__main__":
    build()
