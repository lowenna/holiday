try:
    Import("env")
    IN_SCOPED_SCONS = True
except NameError:
    IN_SCOPED_SCONS = False

import http.client
import os
import socket
import sys
import time
import urllib.parse
import uuid

def _send_multipart_fast(url, bin_path):
    parsed = urllib.parse.urlparse(url)
    host = parsed.hostname
    port = parsed.port or 80
    path = parsed.path + (f"?{parsed.query}" if parsed.query else "")

    with open(bin_path, "rb") as f:
        fw_data = f.read()

    boundary = "----EspOtaBoundary" + uuid.uuid4().hex
    header = (
        f"--{boundary}\r\n"
        f'Content-Disposition: form-data; name="update"; filename="{os.path.basename(bin_path)}"\r\n'
        f"Content-Type: application/octet-stream\r\n\r\n"
    ).encode("utf-8")
    footer = f"\r\n--{boundary}--\r\n".encode("utf-8")
    total_bytes = len(header) + len(fw_data) + len(footer)

    t0 = time.time()
    conn = http.client.HTTPConnection(host, port, timeout=45)
    conn.connect()
    conn.sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
    try:
        conn.sock.setsockopt(socket.SOL_SOCKET, socket.SO_SNDBUF, 65536)
    except OSError:
        pass

    conn.putrequest("POST", path)
    conn.putheader("Content-Type", f"multipart/form-data; boundary={boundary}")
    conn.putheader("Content-Length", str(total_bytes))
    conn.putheader("Connection", "close")
    conn.endheaders()

    conn.send(header)
    view = memoryview(fw_data)
    chunk_sz = 32768
    for off in range(0, len(fw_data), chunk_sz):
        conn.send(view[off:off + chunk_sz])
    conn.send(footer)

    resp = conn.getresponse()
    body_txt = resp.read().decode("utf-8", errors="replace").strip()
    dt = max(0.01, time.time() - t0)
    kb_s = (len(fw_data) / 1024.0) / dt
    conn.close()
    return resp.status, resp.reason, body_txt, dt, kb_s

def push_ota(source, target, env):
    bin_path = str(source[0])
    url = env.GetProjectOption("custom_ota_url", "").strip()
    if not url:
        raise RuntimeError("[OTA] Missing 'custom_ota_url' in platformio.ini")
    if not url.endswith("/update"):
        url = url.rstrip("/") + "/update"

    sz = os.path.getsize(bin_path)
    full_url = f"{url}?size={sz}"
    print(f"[OTA] Uploading {sz} bytes to {full_url} ...")

    try:
        status, reason, body_txt, dt, kb_s = _send_multipart_fast(full_url, bin_path)
        print(f"[OTA] Response {status} ({dt:.1f}s, {kb_s:.0f} KB/s): {body_txt}")
    except Exception as e:
        reason_str = str(getattr(e, 'reason', e))
        if any(k in reason_str for k in ('getaddrinfo failed', 'Name or service not known', 'timed out', 'refused', 'No route to host')):
            print(f"[OTA] ERROR: Could not connect to {url}: {reason_str}")
            sys.exit(1)
        print(f"[OTA] Upload finished or device rebooted: {e}")

if IN_SCOPED_SCONS:
    env.Replace(UPLOADCMD="cmd /c exit 0")
    env.AddPostAction("upload", push_ota)

def _get_ini_host(fw_path):
    ini = os.path.join(os.path.dirname(os.path.abspath(fw_path)), "..", "platformio.ini")
    if not os.path.isfile(ini):
        ini = "platformio.ini"
    if not os.path.isfile(ini):
        return "countdown.local"
    want_ws = "waveshare" in os.path.basename(fw_path).lower()
    cur, fb = "", ""
    for raw in open(ini, encoding="utf-8", errors="ignore"):
        s = raw.split(";", 1)[0].split("#", 1)[0].strip()
        if s.startswith("[env:") and s.endswith("]"):
            cur = s[5:-1].strip().lower()
        elif ("ota" in cur or "env" in cur) and "=" in s:
            k, v = [x.strip() for x in s.split("=", 1)]
            if k.lower() in ("upload_port", "custom_ota_host", "custom_ota_url", "ota_host"):
                if not v or v.lower().startswith("com"):
                    continue
                is_ws = ("waveshare" in cur) or ("43c" in cur) or ("s3" in cur)
                if want_ws == is_ws:
                    return v
                if not fb:
                    fb = v
    return fb or "countdown.local"

if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit(1)
    fw = sys.argv[1]
    host = sys.argv[2] if len(sys.argv) >= 3 else _get_ini_host(fw)
    host = host.rstrip("/")
    if host.lower().endswith("/update"):
        host = host[:-7]
    if not host.startswith("http"):
        host = "http://" + host
    sz = os.path.getsize(fw)
    url = f"{host}/update?size={sz}"
    print(f"[OTA] Uploading {sz} bytes to {url} ...")
    try:
        status, reason, body_txt, dt, kb_s = _send_multipart_fast(url, fw)
        if status != 200:
            print(f"[OTA] ERROR: HTTP {status} {reason}: {body_txt}")
            sys.exit(1)
        print(f"[OTA] Response {status} ({dt:.1f}s, {kb_s:.0f} KB/s): {body_txt}")
    except (http.client.RemoteDisconnected, ConnectionResetError) as e:
        print(f"[OTA] Device rebooted after receiving firmware: {e}")
    except Exception as e:
        print(f"[OTA] ERROR: OTA upload failed to {host}: {e}")
        sys.exit(1)