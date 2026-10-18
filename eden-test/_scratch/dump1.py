import subprocess, sys, os
os.chdir(os.path.dirname(os.path.abspath(__file__)))
names = ["sub_82A7CE28", "sub_82A7E5A8", "sub_824683B0"]
out = open("dump_bodies.txt", "w", encoding="utf-8")
for n in names:
    r = subprocess.run([sys.executable, "rdf.py", "--span=600", n],
                       capture_output=True, text=True, encoding="utf-8", errors="replace")
    out.write(r.stdout or "")
    out.write("\n")
out.close()
print("done")
