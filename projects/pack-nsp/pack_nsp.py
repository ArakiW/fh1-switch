#!/usr/bin/env python3
"""
pack_nsp.py - pack a .nro as an installable Switch NSP forwarder.

Output: a .nsp file with a single NRO entry plus a synthetic
control.nacp + ProgramInfo.xml that DBI / Goldleaf / Tinfoil can
install onto the home menu (Album).

Why this exists: the Switch home menu only shows entries that are
NSP-installed. A bare .nro on the SD card is invisible to Album;
it's only visible to the Homebrew Launcher (HBL). For demo /
harness use, a 30 KB forwarder NSP is a much friendlier delivery
mechanism than asking the user to launch HBL by hand.

Usage:
    python3 pack_nsp.py <input.nro> <output.nsp> [title_name] [author] [version]

This implementation is intentionally hand-rolled (no hactoolnet,
no libhac). The NSP file format is just a PFS0 container with
a 16 KB control.nacp + the .nro + a small ProgramInfo.xml. The
spec is public and the format is short enough that we own the
build chain end-to-end.

PFS0 / NSP format references:
  - http://switchbrew.org/wiki/NSP
  - http://switchbrew.org/wiki/Title_keys
"""
import struct
import sys
import os
import hashlib
import argparse

# Title ID for the forwarder. Using a fixed test/debug title ID
# (0x05) so DBI will accept it on any console. Real products would
# use a registered title ID; for an unsigned dev build this works.
TITLE_ID = 0x0100000000000005

def pfs0_hash(data: bytes) -> bytes:
    """PFS0 uses SHA256 of each 16 KiB block."""
    return hashlib.sha256(data).digest()

def build_nacp_with_id(title_name: str, author: str, version: str, title_id: int) -> bytes:
    """Build a 16 KiB control.nacp with explicit title id."""
    nacp = bytearray(0x4000)
    struct.pack_into('<I', nacp, 0x00, 0x30000)
    struct.pack_into('<Q', nacp, 0x10, title_id)
    name_bytes = title_name.encode('utf-8')[:0x1FF] + b'\x00'
    author_bytes = author.encode('utf-8')[:0xFF] + b'\x00'
    nacp[0x18:0x18 + len(name_bytes)] = name_bytes
    nacp[0x218:0x218 + len(author_bytes)] = author_bytes
    return bytes(nacp)

def build_nacp(title_name: str, author: str, version: str) -> bytes:
    return build_nacp_with_id(title_name, author, version, TITLE_ID)

def build_programinfo_xml(title_id: int, title_name: str, author: str) -> bytes:
    """ProgramInfo.xml -- the loader reads title id + version + names."""
    return (
        '<?xml version="1.0" encoding="utf-8"?>\n'
        '<ProgramInfo>\n'
        f'  <Id>0x{title_id:016x}</Id>\n'
        '  <Type>Application</Type>\n'
        '  <Version>0x30000</Version>\n'
        '  <Flags>0x00</Flags>\n'
        f'  <Name><NativeString>{title_name}</NativeString></Name>\n'
        f'  <Author><NativeString>{author}</NativeString></Author>\n'
        '</ProgramInfo>\n'
    ).encode('utf-8')

def build_pfs0(files: list) -> bytes:
    """Pack a list of (name, data) into a PFS0 container.
    
    PFS0 layout (per http://switchbrew.org/wiki/PFS0):
      Header (0x24 = 36 bytes):
        0x00: magic 'PFS0' (4)
        0x04: version u32 (0)
        0x08: total size u32
        0x0C: file count u32
        0x10: hash table size u32  (SHA-256 per 16 KiB block, all files)
        0x14: file table size u32   (0x18 bytes per entry)
        0x18: hash table offset u32
        0x1C: file table offset u32
        0x20: string table offset u32
      Then hash table: 0x10 bytes per 16 KiB block of any file
      Then file table: 0x18 bytes per entry
        (offset u64, size u64, hash_count u32, name_offset u32)
      Then string table: null-terminated file names
      Then file data (16 KiB aligned)
    """
    HEADER_SIZE = 0x24
    HASH_ENTRY = 0x10
    FILE_ENTRY = 0x18
    ALIGN = 0x4000
    
    n = len(files)
    
    # Hash table: SHA-256 per 16 KiB block, summed across all files.
    # The previous build used `n * HASH_ENTRY` which is wrong — it must be
    # sum(nblocks * HASH_ENTRY) so that file_table_offset / string_table_offset
    # in the header match the actual on-disk layout.
    hash_table = b''
    file_nblocks = []
    for name, data in files:
        nblocks = (len(data) + ALIGN - 1) // ALIGN
        file_nblocks.append(nblocks)
        for i in range(nblocks):
            block = data[i * ALIGN:(i + 1) * ALIGN]
            if len(block) < ALIGN:
                block = block + b'\x00' * (ALIGN - len(block))
            hash_table += pfs0_hash(block)
    hash_table_size = len(hash_table)
    file_table_size = n * FILE_ENTRY
    
    # String table
    string_table = b''
    name_offsets = []
    cur_string_offset = 0
    for name, _ in files:
        name_bytes = name.encode('utf-8') + b'\x00'
        name_offsets.append(cur_string_offset)
        string_table += name_bytes
        cur_string_offset += len(name_bytes)
    
    # Offsets (header says, then on-disk)
    hash_table_offset = HEADER_SIZE
    file_table_offset = hash_table_offset + hash_table_size
    string_table_offset = file_table_offset + file_table_size
    # data_offset must be 16 KiB aligned (PFS0 spec). The previous formula
    # `(x + ALIGN - 1) & ~(ALIGN - 1)` returns 0 when `x < ALIGN` because
    # Python's `~ALIGN-1` is a negative infinite-precision int that masks
    # out everything when ANDed with a small positive value. Use ceiling
    # division instead, which works for any x.
    data_offset = ((string_table_offset + len(string_table) + ALIGN - 1) // ALIGN) * ALIGN

    # Body (data section, 16 KiB aligned per file)
    body = b''
    cur_data_offset = data_offset
    for i, (name, data) in enumerate(files):
        nblocks = (len(data) + ALIGN - 1) // ALIGN
        body += data + b'\x00' * (nblocks * ALIGN - len(data))
        cur_data_offset += nblocks * ALIGN
    total_size = data_offset + len(body)
    
    # Header
    header = struct.pack(
        '<4sIIIIIIII',
        b'PFS0', 0, total_size, n,
        hash_table_size, file_table_size,
        hash_table_offset, file_table_offset, string_table_offset,
    )
    assert len(header) == HEADER_SIZE, f'header is {len(header)} bytes, expected {HEADER_SIZE}'
    
    # File table
    file_table = b''
    cur_data_offset = data_offset
    for i, (name, data) in enumerate(files):
        file_table += struct.pack(
            '<QQII',
            cur_data_offset, len(data),
            file_nblocks[i], name_offsets[i],
        )
        cur_data_offset += file_nblocks[i] * ALIGN
    assert len(file_table) == file_table_size
    
    # Pad between string_table and body so body actually starts at data_offset.
    # Without this the NRO bytes land at the end of string_table (offset ~0x24E),
    # but the PFS0 header advertises data_offset = 0x4000, so any loader that
    # reads from data_offset finds zeroes instead of the NRO.
    pre_data_padding = b'\x00' * (data_offset - (string_table_offset + len(string_table)))
    return header + hash_table + file_table + string_table + pre_data_padding + body

def build_nsp(input_nro: str, output_nsp: str, title_name: str, author: str, version: str, title_id: int = TITLE_ID):
    """Pack an NRO as an installable NSP."""
    with open(input_nro, 'rb') as f:
        nro_data = f.read()

    nacp = build_nacp_with_id(title_name, author, version, title_id)
    programinfo = build_programinfo_xml(title_id, title_name, author)

    files = [
        ('main', nro_data),
        ('control.nacp', nacp),
        ('ProgramInfo.xml', programinfo),
    ]
    pfs0_data = build_pfs0(files)

    # NSP = PFS0 container, no extra header (this is "PFS0-as-NSP" format)
    with open(output_nsp, 'wb') as f:
        f.write(pfs0_data)

    print(f'NSP built: {output_nsp} ({len(pfs0_data)} bytes)')
    print(f'Title ID: 0x{title_id:016X}')
    print(f'Title:     {title_name}')
    print(f'Author:    {author}')

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('input', help='Input .nro file')
    parser.add_argument('output', help='Output .nsp file')
    parser.add_argument('--title', default='Switch Homebrew', help='Title name')
    parser.add_argument('--author', default='FH1-Switch', help='Author name')
    parser.add_argument('--version', default='0.1.0', help='Version string')
    parser.add_argument('--title-id', type=lambda v: int(v, 0), default=TITLE_ID,
                        help=f'Title ID as hex/dec int (default 0x{TITLE_ID:X}). DBI needs unique per install.')
    args = parser.parse_args()

    if not os.path.isfile(args.input):
        print(f'ERROR: input file not found: {args.input}', file=sys.stderr)
        return 1
    build_nsp(args.input, args.output, args.title, args.author, args.version, args.title_id)
    return 0

if __name__ == '__main__':
    sys.exit(main())