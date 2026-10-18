import io, os, sys

DOC = r"E:/AI/FH1_SWITCH/docs/FH1-SESSION-2026-10-05-evening.md"
ADD = r"E:/AI/FH1_SWITCH/eden-test/_scratch/doc-sec57.md"


def stat(path):
    b = open(path, "rb").read()
    return {
        "size": len(b),
        "lines": b.count(b"\n"),
        "cr": b.count(b"\r"),
        "bom": b[:3] == b"\xef\xbb\xbf",
        "data": b,
    }


def main():
    if len(sys.argv) > 1 and sys.argv[1] == "--check":
        s = stat(DOC)
        print("bytes=%d lines=%d CR=%d BOM=%s" % (s["size"], s["lines"], s["cr"], s["bom"]))
        print("tail:")
        sys.stdout.write(s["data"][-400:].decode("utf-8", "replace"))
        return 0

    before = stat(DOC)
    print("BEFORE  bytes=%d lines=%d CR=%d BOM=%s"
          % (before["size"], before["lines"], before["cr"], before["bom"]))
    if before["cr"]:
        print("ABORT: the document already contains CR bytes; refusing to append.")
        return 1
    if before["bom"]:
        print("ABORT: the document starts with a BOM; refusing to append.")
        return 1

    add = stat(ADD)
    print("APPEND  bytes=%d lines=%d CR=%d BOM=%s"
          % (add["size"], add["lines"], add["cr"], add["bom"]))
    if add["cr"] or add["bom"]:
        print("ABORT: the section to append has CR bytes or a BOM.")
        return 1

    payload = add["data"]
    if not payload.endswith(b"\n"):
        payload += b"\n"
        print("        (added the missing final LF to the section)")

    with open(DOC, "ab") as fh:
        fh.write(payload)

    after = stat(DOC)
    print("AFTER   bytes=%d lines=%d CR=%d BOM=%s"
          % (after["size"], after["lines"], after["cr"], after["bom"]))

    # --- verification: append-only must mean the old bytes are untouched ---
    if not after["data"].startswith(before["data"]):
        print("*** FAIL: the original %d bytes are NOT an exact prefix any more."
              % before["size"])
        return 1
    print("OK  original %d bytes are an exact prefix (append-only holds)"
          % before["size"])

    delta = after["size"] - before["size"]
    expect = len(payload)
    print("%s size delta = %d, expected payload = %d"
          % ("OK " if delta == expect else "*** FAIL:", delta, expect))
    if delta != expect:
        return 1

    dl = after["lines"] - before["lines"]
    print("%s line delta = %d, payload LF count = %d"
          % ("OK " if dl == payload.count(b"\n") else "*** FAIL:",
             dl, payload.count(b"\n")))
    if dl != payload.count(b"\n"):
        return 1

    if after["cr"] or after["bom"]:
        print("*** FAIL: CR bytes or BOM appeared.")
        return 1
    print("OK  still pure LF, no BOM, CR count 0")
    return 0


if __name__ == "__main__":
    sys.exit(main())

