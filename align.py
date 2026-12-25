"""Rewrites an APK so uncompressed files start on 4-byte boundaries, which Android 11 and newer require."""
import struct, sys, zipfile
with zipfile.ZipFile(sys.argv[1]) as a, zipfile.ZipFile(sys.argv[2], 'w') as b:
    for i in a.infolist():
        n = zipfile.ZipInfo(i.filename, (2026, 1, 1, 0, 0, 0)); n.compress_type = i.compress_type; n.external_attr = 0o644 << 16
        if i.compress_type == zipfile.ZIP_STORED:
            pad = -(b.fp.tell() + 30 + len(i.filename.encode()) + 6) % 4
            n.extra = struct.pack('<HHH', 0xD935, 2 + pad, 4) + b'\0' * pad
        b.writestr(n, a.read(i))
