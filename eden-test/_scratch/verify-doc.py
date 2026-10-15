import os

DOC = r"E:/AI/FH1_SWITCH/docs/FH1-SESSION-2026-10-05-evening.md"
d = open(DOC, "rb").read()
print("size            :", len(d))
print("starts with BOM :", d.startswith(b"\xef\xbb\xbf"))
print("CR bytes (\\r)   :", d.count(b"\r"))
print("CRLF pairs      :", d.count(b"\r\n"))
print("LF bytes (\\n)   :", d.count(b"\n"))
print("literal 2-char backslash-r occurrences:", d.count(b"\\r"))
print("ends with LF    :", d.endswith(b"\n"))
print()
print("VERDICT: pure-LF, no BOM, append-only =",
      (not d.startswith(b"\xef\xbb\xbf")) and d.count(b"\r") == 0)