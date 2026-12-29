try:
    Import("env")
    IN_SCOPED_SCONS = True
except NameError:
    IN_SCOPED_SCONS = False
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

if IN_SCOPED_SCONS: env.Replace(UPLOADCMD="cmd /c exit 0")
if IN_SCOPED_SCONS: env.AddPostAction("upload", push_ota)

def _get_ini_host(fw_path):
    ini = os.path.join(os.path.dirname(os.path.abspath(fw_path)), "..", "platformio.ini")
    if not os.path.isfile(ini): ini = "platformio.ini"
    if not os.path.isfile(ini): return "countdown.local"
    want_ws = "waveshare" in os.path.basename(fw_path).lower()
    cur, fb = "", ""
    for raw in open(ini, encoding="utf-8", errors="ignore"):
        s = raw.split(";", 1)[0].split("#", 1)[0].strip()
        if s.startswith("[env:") and s.endswith("]"):
            cur = s[5:-1].strip().lower()
        elif ("ota" in cur or "env" in cur) and "=" in s:
            k, v = [x.strip() for x in s.split("=", 1)]
            if k.lower() in ("upload_port", "custom_ota_host", "custom_ota_url", "ota_host"):
                if not v or v.lower().startswith("com"): continue
                is_ws = ("waveshare" in cur) or ("43c" in cur) or ("s3" in cur)
                if want_ws == is_ws: return v
                if not fb: fb = v
    return fb or "countdown.local"

if __name__ == "__main__":
    import os, sys, urllib.request, urllib.error, http.client
    if len(sys.argv) < 2: sys.exit(1)
    fw = sys.argv[1]
    host = sys.argv[2] if len(sys.argv) >= 3 else _get_ini_host(fw)
    host = host.rstrip("/")
    if host.lower().endswith("/update"): host = host[:-7]
    if not host.startswith("http"): host = "http://" + host
    sz = os.path.getsize(fw)
    url = f"{host}/update?size={sz}"
    print(f"[OTA] Uploading {sz} bytes to {url} ...")
    data = open(fw, "rb").read()
    bnd = "----EspOtaBoundary7MA4YWxkTrZu0gW"
    body = f"--{bnd}\r\nContent-Disposition: form-data; name=\"update\"; filename=\"{os.path.basename(fw)}\"\r\nContent-Type: application/octet-stream\r\n\r\n".encode() + data + f"\r\n--{bnd}--\r\n".encode()
    req = urllib.request.Request(url, data=body, method="POST", headers={"Content-Type": f"multipart/form-data; boundary={bnd}", "Content-Length": str(len(body))})
    try:
        with urllib.request.urlopen(req, timeout=45) as r:
            print(f"[OTA] Response {r.status}: {r.read().decode('utf-8','ignore').strip()}")
    except urllib.error.HTTPError as e:
        msg = e.read().decode("utf-8", "ignore").strip()
        print(f"[OTA] ERROR: HTTP {e.code} {e.reason}: {msg}")
        sys.exit(1)
    except (http.client.RemoteDisconnected, ConnectionResetError) as e:
        print(f"[OTA] Device rebooted after receiving firmware: {e}")
    except Exception as e:
        print(f"[OTA] ERROR: OTA upload failed to {host}: {e}")
        sys.exit(1)
