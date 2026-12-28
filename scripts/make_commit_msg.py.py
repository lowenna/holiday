import re
import subprocess
import sys

with open("include/fw_version.h", "r", encoding="utf-8") as f:
    m = re.search(r'"([^"]+)"', f.read())
ver = m.group(1) if m else "unknown"

out = subprocess.check_output(["git", "diff", "--cached", "--name-only"], text=True)
ignore_prefixes = ("firmware/", "ai_context.txt", "include/fw_version.h")
changed = [line.strip() for line in out.splitlines() if line.strip() and not line.strip().startswith(ignore_prefixes)]

if changed:
    summary = ", ".join(changed[:4])
    if len(changed) > 4:
        summary += f" +{len(changed) - 4} more"
    msg = f"Release v{ver}: {summary}"
else:
    msg = f"Release v{ver}"

with open(sys.argv[1], "w", encoding="utf-8") as f:
    f.write(msg)
