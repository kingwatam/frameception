import struct
import unittest

from tools.inspect_pe import PE, PEError


def sample_pe(bits=32, signed=False):
    data = bytearray(0x620)
    data[0:2] = b"MZ"
    struct.pack_into("<I", data, 0x3C, 0x80)
    data[0x80:0x84] = b"PE\0\0"
    opt_size = 224 if bits == 32 else 240
    machine = 0x14C if bits == 32 else 0x8664
    struct.pack_into("<HHIIIHH", data, 0x84, machine, 1, 0, 0, 0, opt_size, 0)
    opt = 0x98
    struct.pack_into("<H", data, opt, 0x10B if bits == 32 else 0x20B)
    struct.pack_into("<I", data, opt + 60, 0x200)
    count_offset = opt + (92 if bits == 32 else 108)
    dirs = opt + (96 if bits == 32 else 112)
    struct.pack_into("<I", data, count_offset, 16)
    struct.pack_into("<II", data, dirs, 0x1000, 40)
    struct.pack_into("<II", data, dirs + 8, 0x1100, 40)
    if signed:
        struct.pack_into("<II", data, dirs + 4 * 8, 0x600, 16)
        struct.pack_into("<IHH", data, 0x600, 16, 0x200, 2)
    section = opt + opt_size
    struct.pack_into("<IIII", data, section + 8, 0x400, 0x1000, 0x400, 0x200)
    struct.pack_into("<IIHHIIIIIII", data, 0x200, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0x1060, 0)
    struct.pack_into("<I", data, 0x260, 0x1070)
    data[0x270:0x280] = b"ExampleExport\0\0\0"
    struct.pack_into("<IIIII", data, 0x300, 1, 0, 0, 0x1130, 1)
    data[0x330:0x33D] = b"KERNEL32.dll\0"
    struct.pack_into("<IIIIII", data, 0x400, 0xFEEF04BD, 0x10000,
                     0x00040003, 0x000000A8, 0x00040003, 0)
    return bytes(data)


class PEInventoryTests(unittest.TestCase):
    def test_32_and_64_bit_metadata(self):
        for bits in (32, 64):
            with self.subTest(bits=bits):
                report = PE(sample_pe(bits)).report("synthetic.dll")
                self.assertEqual(report["bits"], bits)
                self.assertEqual(report["exports"], ["ExampleExport"])
                self.assertEqual(report["imported_libraries"], ["KERNEL32.dll"])
                self.assertEqual(report["fixed_version_unverified"]["file"], "4.3.0.168")
                self.assertFalse(report["certificate"]["embedded_certificate_table"])

    def test_certificate_is_detected_not_verified(self):
        cert = PE(sample_pe(signed=True)).certificate()
        self.assertTrue(cert["embedded_certificate_table"])
        self.assertFalse(cert["signature_verified"])

    def test_invalid_files_are_rejected(self):
        with self.assertRaises(PEError):
            PE(b"not a PE")
        with self.assertRaises(PEError):
            PE(sample_pe()[:100])


if __name__ == "__main__":
    unittest.main()
