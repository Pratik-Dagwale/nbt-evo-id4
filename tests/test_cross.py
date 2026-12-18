"""Build-only checks for the Debian x64 cross-compiler fallback. No PE is run."""
import subprocess
import sys
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest


BUILDER = Path(__file__).resolve().parents[1] / "tools" / "cross.py"
C_SOURCE = r"""
#include <stddef.h>
#include <stdint.h>
_Static_assert(sizeof(void *) == 8 && sizeof(wchar_t) == 2, "Incorrect ABI");
extern int MessageBoxW(void *, const wchar_t *, const wchar_t *, uint32_t);
extern _Noreturn void ExitProcess(uint32_t);
static wchar_t out[1024];
static const wchar_t *const labels[] = {L"One", L"Two", L"Three"};
void start(void) {
    int a = MessageBoxW(0, L"Test 🌐", L"Demo", 0);
    out[0] = L'0' + a;
    MessageBoxW(0, out, labels[(unsigned)a % 3], 0);
    ExitProcess(0);
}
"""
IMPORTS = "KERNEL32.dll ExitProcess\nUSER32.dll MessageBoxW\n"


class CrossTest(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.exe = self.root / "test.exe"

    def build(self, source=C_SOURCE, imports=IMPORTS):
        (self.root / "test.c").write_text(source, encoding="utf-8")
        (self.root / "imports.txt").write_text(imports, encoding="ascii")
        subprocess.run([sys.executable, BUILDER, "test.c", "imports.txt", self.exe],
                       cwd=self.root, check=True, capture_output=True)
        return self.exe.read_bytes()

    def test_image(self):
        data = self.build()
        self.assertEqual(data[:2], b"MZ")
        self.assertIn("Test 🌐".encode("utf-16-le"), data)
        report = subprocess.check_output(["objdump", "-x", self.exe], text=True)
        for term in ("pei-x86-64", "(PE32+)", "(Windows GUI)", "KERNEL32.dll",
                     "USER32.dll", "MessageBoxW", "ExitProcess", "DIR64",
                     "NX_COMPAT", "DYNAMIC_BASE", ".pdata", ".xdata", ".bss"):
            self.assertIn(term, report)
        self.assertEqual(data, self.build())

    def test_missing_entry(self):
        with self.assertRaises(subprocess.CalledProcessError):
            self.build(C_SOURCE.replace("void start", "void other"))

    def test_missing_import(self):
        with self.assertRaises(subprocess.CalledProcessError):
            self.build(imports="KERNEL32.dll ExitProcess\n")

    def test_invalid_import(self):
        with self.assertRaises(subprocess.CalledProcessError):
            self.build(imports=IMPORTS + "../extra.dll Name\n")

    def test_large_stack(self):
        source = C_SOURCE.replace("static wchar_t out[1024];", "").replace(
            "void start(void) {", "void start(void) { wchar_t out[5000] = {0};")
        with self.assertRaises(subprocess.CalledProcessError):
            self.build(source)


if __name__ == "__main__":
    unittest.main()
