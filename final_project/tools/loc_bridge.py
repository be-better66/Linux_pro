#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""PC 侧定位桥：Windows 无线网卡扫描 AP -> 阿里云聚美智数 -> 板子 HTTP 取 JSON。

用法：
    python tools/loc_bridge.py --port 8090
    python tools/loc_bridge.py --once          # 只扫描+请求一次，打印结果
    python tools/loc_bridge.py --scan          # 只看扫描到的 AP

板端：
    loc_source=bridge
    loc_bridge_host=<PC-IP>   (ICS 一般是 192.168.137.1)
    loc_bridge_port=8090
    loc_bridge_path=/loc
"""

import argparse
import json
import os
import re
import subprocess
import sys
import time
import urllib.error
import urllib.parse
import urllib.request

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CFG = os.path.join(ROOT, "res", "car", "api.cfg")
CACHE_SEC = 300

_cache = {"time": 0.0, "body": None, "aps": 0}


def load_cfg():
    d = {}
    try:
        with open(CFG, encoding="utf-8") as fp:
            for line in fp:
                line = line.strip()
                if line and not line.startswith("#") and "=" in line:
                    k, v = line.split("=", 1)
                    d[k.strip()] = v.strip()
    except OSError:
        pass
    return d


def _decode(raw):
    for enc in ("mbcs", "utf-8", "gbk", "latin-1"):
        try:
            return raw.decode(enc)
        except Exception:
            continue
    return raw.decode("utf-8", "replace")


def _scan_once():
    """解析一次 netsh wlan show networks mode=bssid。"""
    try:
        p = subprocess.run(
            ["netsh", "wlan", "show", "networks", "mode=bssid"],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=20)
    except Exception as e:
        print("netsh failed:", e, file=sys.stderr)
        return []
    text = _decode(p.stdout)
    aps = []
    ssid = ""
    cur = None
    for line in text.splitlines():
        s = line.strip()
        m = re.match(r"SSID\s+\d+\s*:\s*(.*)$", s)
        if m:
            ssid = m.group(1).strip()
            continue
        m = re.match(r"BSSID\s+\d+\s*:\s*([0-9a-fA-F:]{17})", s)
        if m:
            if cur:
                aps.append(cur)
            cur = {"bssid": m.group(1).lower(), "signal": 50, "ssid": ssid}
            continue
        m = re.match(r"(?:Signal|信号)\s*:\s*(\d+)%", s)
        if m and cur:
            cur["signal"] = int(m.group(1))
    if cur:
        aps.append(cur)

    out = []
    seen = set()
    for a in aps:
        if a["bssid"] in seen:
            continue
        seen.add(a["bssid"])
        out.append((a["bssid"], a["signal"], a["ssid"]))
    return out


def force_wlan_scan():
    """Windows 已连接时不会全信道扫描，调用 WlanScan 强制扫一次。"""
    try:
        import ctypes
        import ctypes.wintypes as wt

        class GUID(ctypes.Structure):
            _fields_ = [
                ("Data1", wt.DWORD), ("Data2", wt.WORD),
                ("Data3", wt.WORD), ("Data4", ctypes.c_ubyte * 8),
            ]

        class WLAN_INTERFACE_INFO(ctypes.Structure):
            _fields_ = [
                ("InterfaceGuid", GUID),
                ("strInterfaceDescription", ctypes.c_wchar * 256),
                ("isState", wt.DWORD),
            ]

        class WLAN_INTERFACE_INFO_LIST(ctypes.Structure):
            _fields_ = [
                ("dwNumberOfItems", wt.DWORD), ("dwIndex", wt.DWORD),
                ("InterfaceInfo", WLAN_INTERFACE_INFO * 1),
            ]

        api = ctypes.windll.wlanapi
        handle = wt.HANDLE()
        ver = wt.DWORD()
        if api.WlanOpenHandle(2, None, ctypes.byref(ver),
                              ctypes.byref(handle)) != 0:
            return False
        pp = ctypes.POINTER(WLAN_INTERFACE_INFO_LIST)()
        if api.WlanEnumInterfaces(handle, None, ctypes.byref(pp)) != 0:
            api.WlanCloseHandle(handle, None)
            return False
        lst = pp.contents
        if lst.dwNumberOfItems == 0:
            api.WlanCloseHandle(handle, None)
            return False
        guid = lst.InterfaceInfo[0].InterfaceGuid
        rc = api.WlanScan(handle, ctypes.byref(guid), None, None, None)
        api.WlanCloseHandle(handle, None)
        return rc == 0
    except Exception:
        return False


def scan_aps(retries=3):
    """Windows 扫描有缓存/节流；少于 2 个就强制扫描并重试。"""
    last = _scan_once()
    if len(last) < 2:
        if force_wlan_scan():
            time.sleep(4)
        last = _scan_once()
    for i in range(retries):
        if len(last) >= 2:
            return last
        last = _scan_once()
        if i + 1 < retries:
            time.sleep(2)
    return last


def make_macs(aps):
    parts = []
    for bssid, signal, ssid in aps:
        ssid = re.sub(r"[|,]", " ", ssid)[:32]
        parts.append("%s,%d,%s,0" % (bssid, signal, ssid))
    return "|".join(parts)


def query_aliyun(aps):
    if len(aps) < 2:
        return {
            "code": 200,
            "msg": "扫描不到 2 个 AP（阿里云 WiFi 定位至少需要 2 个 BSSID）",
            "data": {"error": -2, "location": "", "radius": 0},
        }

    cfg = load_cfg()
    gateway = cfg.get("loc_gateway", "")
    appcode = cfg.get("loc_appcode", "")
    imei = cfg.get("loc_imei", "868124081390014")
    if not gateway or not appcode:
        return {"code": 500, "msg": "api.cfg 缺少 loc_gateway / loc_appcode",
                "data": {"error": -3}}

    form = urllib.parse.urlencode({
        "accesstype": "1",
        "imei": imei,
        "ctime": str(int(time.time())),
        "macs": make_macs(aps),
        "coor": "GCJ02",
    }).encode("utf-8")
    req = urllib.request.Request(
        "https://%s/location/baidu/iot" % gateway, data=form,
        headers={
            "Authorization": "APPCODE " + appcode,
            "Content-Type": "application/x-www-form-urlencoded",
        }, method="POST")
    try:
        with urllib.request.urlopen(req, timeout=20) as r:
            return json.loads(r.read().decode("utf-8", "replace"))
    except urllib.error.HTTPError as e:
        body = e.read().decode("utf-8", "replace")
        return {"code": e.code, "msg": body[:300],
                "data": {"error": -4}}
    except Exception as e:
        return {"code": 500, "msg": "%s: %s" % (type(e).__name__, e),
                "data": {"error": -5}}


def get_location(force=False):
    now = time.time()
    if not force and _cache["body"] is not None and now - _cache["time"] < CACHE_SEC:
        return _cache["body"], _cache["aps"]

    aps = scan_aps()
    result = query_aliyun(aps)
    _cache["time"] = now
    _cache["body"] = result
    _cache["aps"] = len(aps)
    print("[bridge] APs=%d result=%s" %
          (len(aps), json.dumps(result, ensure_ascii=False)[:220]),
          flush=True)
    return result, len(aps)


def run_server(host, port):
    from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

    class Handler(BaseHTTPRequestHandler):
        def _send(self, obj, code=200):
            body = json.dumps(obj, ensure_ascii=False).encode("utf-8")
            self.send_response(code)
            self.send_header("Content-Type", "application/json; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def do_GET(self):
            if self.path.startswith("/health"):
                aps = scan_aps()
                self._send({"ok": True, "aps": len(aps)})
            elif self.path.startswith("/scan"):
                self._send({"aps": [
                    {"bssid": b, "signal": s, "ssid": n}
                    for b, s, n in scan_aps()]})
            else:
                obj, _ = get_location(force=("force=1" in self.path))
                self._send(obj)

        def do_POST(self):
            obj, _ = get_location(force=False)
            self._send(obj)

        def log_message(self, fmt, *args):
            pass

    srv = ThreadingHTTPServer((host, port), Handler)
    print("loc bridge: http://%s:%d/loc  ctrl+c 退出" % (host, port), flush=True)
    srv.serve_forever()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--host", default="0.0.0.0")
    ap.add_argument("--port", type=int, default=8090)
    ap.add_argument("--once", action="store_true")
    ap.add_argument("--scan", action="store_true")
    args = ap.parse_args()

    if args.scan:
        aps = scan_aps()
        print("APs=%d" % len(aps))
        for b, s, n in aps:
            print("  %s  %3d%%  %s" % (b, s, n))
        return 0

    if args.once:
        obj, n = get_location(force=True)
        print(json.dumps(obj, ensure_ascii=False, indent=2))
        return 0 if n >= 2 else 2

    run_server(args.host, args.port)
    return 0


if __name__ == "__main__":
    sys.exit(main())
