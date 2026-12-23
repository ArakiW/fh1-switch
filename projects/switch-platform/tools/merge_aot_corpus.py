#!/usr/bin/env python3
"""merge_aot_corpus.py -- Merges disc corpus.blob with pinyon-shift's
config/fh1-aot-pipelines.json runtime-patched FH1 shaders and exact PS
param_gen / interpolator metadata into a unified FH1C corpus for
fh1_corpus_to_dkpk.exe.

Packs AOT metadata into CorpusRecord.reserved (uint16):
  bit 15 (0x8000): valid AOT metadata flag
  bit  4 (0x0010): param_gen_enable (PS vPos/vFace)
  bits 3:0 (0x0F): param_gen_interpolator (0..15)
"""

import hashlib
import json
import pathlib
import struct
import sys

NOP = bytes.fromhex("c80000000000000002000000")
STAGES = {"vertex": 0, "pixel": 1}


def apply_edits(base: bytes, edits: list) -> bytes:
    code = bytearray(base)
    for edit in edits:
        if len(edit) == 1:
            idx = edit[0] * 12
            code[idx : idx + 12] = NOP
        else:
            word_off = edit[0] * 4
            word = struct.unpack_from(">I", code, word_off)[0] ^ edit[1]
            struct.pack_into(">I", code, word_off, word)
    return bytes(code)


def highest_bit_plus_1(mask: int) -> int:
    return mask.bit_length()


def main() -> int:
    root = pathlib.Path(r"E:\AI\FH1_SWITCH")
    corpus_in = root / ".local" / "win-host-tools" / "corpus" / "corpus.blob"
    catalog_in = root / ".local" / "pinyon-shift" / "config" / "fh1-aot-pipelines.json"
    corpus_out = root / ".local" / "win-host-tools" / "corpus" / "corpus_with_aot.blob"

    blob = corpus_in.read_bytes()
    magic, ver, count = struct.unpack_from("<4sII", blob, 0)
    assert magic == b"FH1C" and ver == 1, f"Bad corpus header: {magic} v{ver}"

    # Read all disc corpus shaders.
    records = []  # list of [stage, ic, reserved, code]
    by_stage_sha = {}  # (stage, SHA256_UPPER) -> record index
    by_stage_code = {}  # (stage, code_bytes) -> record index
    off = 12
    for _ in range(count):
        st, ic, res, sz = struct.unpack_from("<BBHI", blob, off)
        off += 8
        code = blob[off : off + sz]
        off += sz
        idx = len(records)
        records.append([st, ic, 0, code])
        sha = hashlib.sha256(code).hexdigest().upper()
        by_stage_sha[(st, sha)] = idx
        by_stage_code[(st, code)] = idx

    # Read AOT catalog and extract per-shader interpolator count & param_gen metadata.
    cat = json.loads(catalog_in.read_text(encoding="utf-8"))
    vs_ic_max = {}   # ucode_hash -> max dense interpolator count
    ps_ic_max = {}   # ucode_hash -> max dense interpolator count
    ps_pg = {}       # ucode_hash -> (param_gen_enable, param_gen_interpolator)

    for hex_pipe in cat["pipelines"]:
        d = bytes.fromhex(hex_pipe)
        vh, vm, ph, pm = struct.unpack_from("<QQQQ", d, 0)
        vic = highest_bit_plus_1(vm & 0xFFFF)
        if vic > vs_ic_max.get(vh, 0):
            vs_ic_max[vh] = vic
        if ph:
            pic = highest_bit_plus_1(pm & 0xFFFF)
            if pic > ps_ic_max.get(ph, 0):
                ps_ic_max[ph] = pic
            pg_en = (pm >> 40) & 1
            pg_idx = (pm >> 41) & 0xF
            if pg_en:
                ps_pg[ph] = (1, pg_idx)
            elif ph not in ps_pg:
                ps_pg[ph] = (0, 0)

    updated_existing = 0
    added_patched = 0
    missing_base = 0
    pg_tagged = 0

    for hex_hash, (stage_name, base_sha, edits) in cat["shaders"].items():
        st = STAGES[stage_name]
        uhash = int(hex_hash, 16)
        base_idx = by_stage_sha.get((st, base_sha))
        if base_idx is None:
            missing_base += 1
            continue
        base_ic = records[base_idx][1]
        base_code = records[base_idx][3]
        code = apply_edits(base_code, edits) if edits else base_code

        if st == 0:
            ic = max(base_ic, vs_ic_max.get(uhash, 0))
            res = 0x8000
        else:
            ic = max(base_ic, ps_ic_max.get(uhash, 0))
            pg_en, pg_idx = ps_pg.get(uhash, (0, 0))
            res = 0x8000 | ((pg_en & 1) << 4) | (pg_idx & 0xF)
            if pg_en:
                pg_tagged += 1

        existing_idx = by_stage_code.get((st, code))
        if existing_idx is not None:
            records[existing_idx][1] = max(records[existing_idx][1], ic)
            records[existing_idx][2] = res
            updated_existing += 1
        else:
            idx = len(records)
            records.append([st, ic, res, code])
            by_stage_code[(st, code)] = idx
            added_patched += 1

    out = bytearray(struct.pack("<4sII", b"FH1C", 1, len(records)))
    for st, ic, res, code in records:
        out += struct.pack("<BBHI", st, ic, res, len(code))
        out += code
    corpus_out.write_bytes(bytes(out))

    print(
        f"Wrote {corpus_out} ({len(out)} B): total={len(records)} "
        f"(disc={count}, updated_aot={updated_existing}, added_patched={added_patched}, "
        f"ps_param_gen={pg_tagged}, missing_base={missing_base})"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
