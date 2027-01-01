"""Compile the embedded HLSL on Windows without opening a capture session."""

import ctypes
import sys
import unittest
from pathlib import Path


SOURCE = Path(__file__).resolve().parents[1] / "windows" / "motion_doubler.cpp"
START = 'constexpr char kShaders[] = R"hlsl('
END = ')hlsl";'


def embedded_shader():
    text = SOURCE.read_text(encoding="utf-8")
    if text.count(START) != 1 or text.count(END) != 1:
        raise ValueError("Could not locate exactly one embedded shader")
    return text.split(START, 1)[1].split(END, 1)[0].encode("utf-8")


def blob_contents(blob):
    table = ctypes.cast(blob, ctypes.POINTER(ctypes.POINTER(ctypes.c_void_p)))[0]
    pointer_fn = ctypes.WINFUNCTYPE(ctypes.c_void_p, ctypes.c_void_p)(table[3])
    size_fn = ctypes.WINFUNCTYPE(ctypes.c_size_t, ctypes.c_void_p)(table[4])
    return ctypes.string_at(pointer_fn(blob), size_fn(blob))


def release_blob(blob):
    if blob.value:
        table = ctypes.cast(blob, ctypes.POINTER(ctypes.POINTER(ctypes.c_void_p)))[0]
        release = ctypes.WINFUNCTYPE(ctypes.c_ulong, ctypes.c_void_p)(table[2])
        release(blob)


class ShaderCompilationTests(unittest.TestCase):
    def test_embedded_shader_contains_all_entry_points(self):
        source = embedded_shader()
        for entry in (b"EstimateMotion", b"FullscreenVertex", b"Interpolate"):
            with self.subTest(entry=entry):
                self.assertIn(entry, source)

    @unittest.skipUnless(sys.platform == "win32", "requires the Windows system shader compiler")
    def test_system_compiler_accepts_all_shader_stages(self):
        class ShaderMacro(ctypes.Structure):
            _fields_ = [("name", ctypes.c_char_p), ("definition", ctypes.c_char_p)]

        kernel = ctypes.WinDLL("kernel32", use_last_error=True)
        kernel.GetSystemDirectoryW.argtypes = [ctypes.c_wchar_p, ctypes.c_uint]
        kernel.GetSystemDirectoryW.restype = ctypes.c_uint
        system_dir = ctypes.create_unicode_buffer(32768)
        length = kernel.GetSystemDirectoryW(system_dir, len(system_dir))
        if not length or length >= len(system_dir):
            raise ctypes.WinError(ctypes.get_last_error())

        compiler = ctypes.WinDLL(
            str(Path(system_dir.value) / "d3dcompiler_47.dll"),
            winmode=0x00000800,  # LOAD_LIBRARY_SEARCH_SYSTEM32
        )
        compile_shader = compiler.D3DCompile
        compile_shader.argtypes = [
            ctypes.c_void_p, ctypes.c_size_t, ctypes.c_char_p,
            ctypes.POINTER(ShaderMacro), ctypes.c_void_p, ctypes.c_char_p,
            ctypes.c_char_p, ctypes.c_uint, ctypes.c_uint,
            ctypes.POINTER(ctypes.c_void_p), ctypes.POINTER(ctypes.c_void_p),
        ]
        compile_shader.restype = ctypes.c_int32
        source = embedded_shader()
        source_buffer = ctypes.create_string_buffer(source)
        flags = (1 << 11) | (1 << 15)  # strictness and optimisation level 3

        for entry, target, define in (
            (b"EstimateMotion", b"cs_5_0", b"MOTION_COMPUTE"),
            (b"FullscreenVertex", b"vs_5_0", b"MOTION_VERTEX"),
            (b"Interpolate", b"ps_5_0", b"MOTION_PIXEL"),
        ):
            with self.subTest(entry=entry):
                macros = (ShaderMacro * 2)(ShaderMacro(define, b"1"), ShaderMacro(None, None))
                bytecode = ctypes.c_void_p()
                errors = ctypes.c_void_p()
                try:
                    result = compile_shader(
                        source_buffer, len(source), b"frameception-motion", macros, None,
                        entry, target, flags, 0, ctypes.byref(bytecode), ctypes.byref(errors),
                    )
                    detail = blob_contents(errors).decode("utf-8", errors="replace") if errors.value else ""
                    self.assertGreaterEqual(
                        result, 0, f"{entry.decode()}: HRESULT 0x{result & 0xffffffff:08x}: {detail}"
                    )
                    self.assertTrue(bytecode.value, f"{entry.decode()} returned no bytecode")
                finally:
                    release_blob(errors)
                    release_blob(bytecode)


if __name__ == "__main__":
    unittest.main()
