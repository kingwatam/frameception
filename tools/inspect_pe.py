#!/usr/bin/env python3
"""Report selected PE metadata without loading or executing the file."""

import argparse
import datetime
import hashlib
import json
import re
import struct
from pathlib import Path


class PEError(ValueError):
    pass


class PE:
    def __init__(self, data):
        self.data = data
        if data[:2] != b"MZ":
            raise PEError("missing DOS signature")
        pe = self.unpack("<I", 0x3C)[0]
        if self.bytes(pe, 4) != b"PE\0\0":
            raise PEError("missing PE signature")
        machine, section_count, timestamp, _, _, opt_size, _ = self.unpack(
            "<HHIIIHH", pe + 4
        )
        if section_count > 96:
            raise PEError("too many sections")
        self.machine = machine
        self.timestamp = timestamp
        opt = pe + 24
        self.bytes(opt, opt_size)
        magic = self.unpack("<H", opt)[0]
        if magic == 0x10B:
            self.bits, dirs, count_offset = 32, opt + 96, opt + 92
        elif magic == 0x20B:
            self.bits, dirs, count_offset = 64, opt + 112, opt + 108
        else:
            raise PEError(f"unsupported optional header: {magic:#x}")
        if count_offset + 4 > opt + opt_size:
            raise PEError("truncated optional header")
        self.header_size = self.unpack("<I", opt + 60)[0]
        count = min(self.unpack("<I", count_offset)[0], 16)
        if dirs + count * 8 > opt + opt_size:
            raise PEError("truncated data directories")
        self.directories = [self.unpack("<II", dirs + i * 8) for i in range(count)]
        self.sections = []
        for i in range(section_count):
            off = opt + opt_size + i * 40
            self.bytes(off, 40)
            virtual_size, address, raw_size, raw_offset = self.unpack("<IIII", off + 8)
            self.sections.append((address, virtual_size, raw_offset, raw_size))

    def bytes(self, offset, size):
        if offset < 0 or size < 0 or offset + size > len(self.data):
            raise PEError(f"out-of-bounds read at {offset:#x}")
        return self.data[offset : offset + size]

    def unpack(self, fmt, offset):
        return struct.unpack(fmt, self.bytes(offset, struct.calcsize(fmt)))

    def directory(self, index):
        return self.directories[index] if index < len(self.directories) else (0, 0)

    def offset(self, rva):
        if rva < self.header_size:
            self.bytes(rva, 1)
            return rva
        for address, virtual_size, raw_offset, raw_size in self.sections:
            delta = rva - address
            if 0 <= delta < max(virtual_size, raw_size):
                if delta >= raw_size:
                    raise PEError(f"RVA {rva:#x} has no file data")
                off = raw_offset + delta
                self.bytes(off, 1)
                return off
        raise PEError(f"unmapped RVA {rva:#x}")

    def cstring(self, rva):
        off = self.offset(rva)
        end = self.data.find(b"\0", off, min(off + 4096, len(self.data)))
        if end < 0:
            raise PEError("unterminated string")
        return self.data[off:end].decode("ascii", errors="replace")

    def exports(self):
        rva, size = self.directory(0)
        if not rva or not size:
            return []
        off = self.offset(rva)
        _, _, _, _, _, _, _, count, _, names, _ = self.unpack("<IIHHIIIIIII", off)
        if count > 100000:
            raise PEError("unreasonable export count")
        return [self.cstring(self.unpack("<I", self.offset(names) + i * 4)[0])
                for i in range(count)]

    def imports(self):
        rva, size = self.directory(1)
        if not rva or not size:
            return []
        off = self.offset(rva)
        result = []
        for i in range(min(size // 20, 4096)):
            fields = self.unpack("<IIIII", off + i * 20)
            if not any(fields):
                break
            result.append(self.cstring(fields[3]))
        return result

    def certificate(self):
        # Unlike other PE directories, the certificate address is a file offset.
        off, size = self.directory(4)
        if not off and not size:
            return {"embedded_certificate_table": False}
        if not off or size < 8:
            raise PEError("invalid certificate directory")
        length, revision, cert_type = self.unpack("<IHH", off)
        self.bytes(off, size)
        if length < 8 or length > size:
            raise PEError("invalid certificate entry")
        return {
            "embedded_certificate_table": True,
            "table_bytes": size,
            "first_entry_length": length,
            "revision": f"{revision:#x}",
            "type": f"{cert_type:#x}",
            "signature_verified": False,
        }

    def fixed_version(self):
        # A validated VS_FIXEDFILEINFO signature, not an authenticated version.
        needle = b"\xbd\x04\xef\xfe\x00\x00\x01\x00"
        pos = self.data.find(needle)
        if pos < 0:
            return None
        _, _, fms, fls, pms, pls = self.unpack("<IIIIII", pos)
        version = lambda ms, ls: ".".join(map(str, (ms >> 16, ms & 0xFFFF,
                                                    ls >> 16, ls & 0xFFFF)))
        return {"file": version(fms, fls), "product": version(pms, pls)}

    def relevant_strings(self):
        pattern = re.compile(rb"[\x20-\x7e]{5,}")
        wanted = re.compile(
            r"svp|svsuper|svanalyse|svsmooth|svconvert|avisynth|vapoursynth|"
            r"opencl|cuda|kernel|license|version|\.cl\b",
            re.IGNORECASE,
        )
        seen = set()
        output = []
        for match in pattern.finditer(self.data):
            s = match.group().decode("ascii")
            if wanted.search(s) and len(s) <= 200 and s not in seen:
                seen.add(s)
                output.append(s)
                if len(output) == 100:
                    break
        return output

    def report(self, name):
        try:
            stamp = datetime.datetime.fromtimestamp(
                self.timestamp, tz=datetime.timezone.utc
            ).isoformat()
        except (ValueError, OSError, OverflowError):
            stamp = str(self.timestamp)
        return {
            "file": name,
            "bytes": len(self.data),
            "sha256": hashlib.sha256(self.data).hexdigest(),
            "machine_hex": f"{self.machine:#06x}",
            "bits": self.bits,
            "coff_timestamp_utc_untrusted": stamp,
            "exports": self.exports(),
            "imported_libraries": self.imports(),
            "certificate": self.certificate(),
            "fixed_version_unverified": self.fixed_version(),
            "relevant_ascii_strings_sample": self.relevant_strings(),
        }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("files", nargs="+", type=Path)
    args = parser.parse_args()
    status = 0
    for path in args.files:
        try:
            if path.stat().st_size > 64 * 1024 * 1024:
                raise PEError("file exceeds 64 MiB limit")
            result = PE(path.read_bytes()).report(path.name)
        except (OSError, PEError, struct.error) as exc:
            result = {"file": str(path), "error": str(exc)}
            status = 1
        print(json.dumps(result, indent=2))
    return status


if __name__ == "__main__":
    raise SystemExit(main())
