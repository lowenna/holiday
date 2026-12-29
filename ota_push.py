Import("env")
import urllib.request
import uuid

def push_ota(source, target, env):
    bin_path = str(source[0])
    url = env.GetProjectOption("custom_ota_url", "").strip()
    if not url:
        raise RuntimeError("[OTA] Missing 'custom_ota_url' in platformio.ini")
    if not url.endswith("/update"):
        url = url.rstrip("/") + "/update"

    with open(bin_path, "rb") as f:
        fw_data = f.read()

    boundary = "----PlatformIOOTA" + uuid.uuid4().hex
    header = (
        f"--{boundary}\r\n"
        f'Content-Disposition: form-data; name="update"; filename="firmware.bin"\r\n'
        f"Content-Type: application/octet-stream\r\n\r\n"
    ).encode("utf-8")
    footer = f"\r\n--{boundary}--\r\n".encode("utf-8")
    body = header + fw_data + footer

    full_url = f"{url}?size={len(fw_data)}"
    print(f"[OTA] Uploading {len(fw_data)} bytes to {full_url} ...")

    req = urllib.request.Request(
        full_url,
        data=body,
        headers={
            "Content-Type": f"multipart/form-data; boundary={boundary}",
            "Content-Length": str(len(body)),
        },
        method="POST",
    )

    try:
        with urllib.request.urlopen(req, timeout=45) as resp:
            print("[OTA] Response:", resp.read().decode("utf-8", errors="replace"))
    except Exception as e:
        reason_str = str(getattr(e, 'reason', e))
        if any(k in reason_str for k in ('getaddrinfo failed', 'Name or service not known', 'timed out', 'refused', 'No route to host')):
            print(f'[OTA] ERROR: Could not connect to {host}: {reason_str}')
            sys.exit(1)
        print(f'[OTA] Upload finished or device rebooted: {e}')

env.Replace(UPLOADCMD="cmd /c exit 0")
env.AddPostAction("upload", push_ota)
