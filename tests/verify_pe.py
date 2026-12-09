import struct, sys

path = sys.argv[1]
with open(path, "rb") as f:
    data = f.read()

print(f"File: {path} ({len(data)} bytes)")
pe = struct.unpack_from("<I", data, 0x3C)[0]
assert data[pe:pe+4] == b"PE\0\0"
machine, num_sec = struct.unpack_from("<HH", data, pe+4)
opt_sz = struct.unpack_from("<H", data, pe+20)[0]
magic = struct.unpack_from("<H", data, pe+24)[0]
print(f"Machine: 0x{machine:04x} ({'x64' if machine == 0x8664 else 'OTHER'}), Magic: 0x{magic:04x}, Sections: {num_sec}")
assert machine == 0x8664, "Not x64!"

sec_off = pe + 24 + opt_sz
sections = []
for i in range(num_sec):
    o = sec_off + i * 40
    name = data[o:o+8].rstrip(b"\0").decode(errors="replace")
    vsize, vaddr, rsize, rptr = struct.unpack_from("<IIII", data, o+8)
    sections.append((name, vaddr, vsize, rptr, rsize))

def rva_to_off(rva):
    for _, va, vs, rp, rs in sections:
        if va <= rva < va + max(vs, rs):
            return rp + (rva - va)
    return None

dd_off = pe + 24 + (112 if magic == 0x20B else 96)
imp_rva, imp_sz = struct.unpack_from("<II", data, dd_off + 8)
io = rva_to_off(imp_rva)
dlls = []
while True:
    orig_first, ts, fwd, name_rva, first = struct.unpack_from("<IIIII", data, io)
    if name_rva == 0:
        break
    no = rva_to_off(name_rva)
    end = data.index(b"\0", no)
    dlls.append(data[no:end].decode(errors="replace"))
    io += 20

print("Imported DLLs:")
allowed_prefixes = (
    "kernel32.dll", "user32.dll", "gdi32.dll", "ole32.dll", "shell32.dll",
    "gdiplus.dll", "msvcrt.dll", "advapi32.dll", "api-ms-win-", "ucrtbase.dll",
    "shlwapi.dll", "dwmapi.dll", "windowscodecs.dll"
)
bad = []
for d in dlls:
    ok = any(d.lower().startswith(p) for p in allowed_prefixes)
    print(f"  {'OK ' if ok else 'BAD'} {d}")
    if not ok:
        bad.append(d)

if bad:
    print("FAIL: Non-system DLL dependencies found:", bad)
    sys.exit(1)
print("PASS: Only standard Windows system DLLs imported!")
