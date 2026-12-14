#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""阿里云市场「聚美智数 智能硬件定位」PC 侧联调脚本。

用法：
    # 用基站样例（商品页默认参数）
    python tools/aliyun_loc_test.py --bts 460,0,14242,31504444,99

    # 用 WiFi MAC 列表（2~30 个）
    python tools/aliyun_loc_test.py --macs "aa:bb:cc:dd:ee:01,-40,AP1,0|aa:bb:cc:dd:ee:02,-60,AP2,0"

    # 只读网关/AppCode 是否配置
    python tools/aliyun_loc_test.py --check

凭据从 res/car/api.cfg 读取（loc_gateway / loc_appcode），不写死在本脚本里。
"""

import argparse
import json
import os
import sys
import time
import urllib.error
import urllib.parse
import urllib.request


ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CFG = os.path.join(ROOT, "res", "car", "api.cfg")


def load_cfg():
    cfg = {}
    try:
        with open(CFG, encoding="utf-8") as fp:
            for line in fp:
                line = line.strip()
                if not line or line.startswith("#") or "=" not in line:
                    continue
                k, v = line.split("=", 1)
                cfg[k.strip()] = v.strip()
    except OSError:
        pass
    return cfg


def mask(s):
    return (s[:6] + "..." + s[-4:]) if len(s) > 12 else "***"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--bts", help="基站五元组 mcc,mnc,lac,cellid,signal")
    ap.add_argument("--macs", help="WiFi 列表 mac,signal,ssid,fresh 用 | 连接")
    ap.add_argument("--imei", default="GEC6818-0001")
    ap.add_argument("--coor", default="GCJ02")
    ap.add_argument("--check", action="store_true")
    args = ap.parse_args()

    cfg = load_cfg()
    gateway = cfg.get("loc_gateway", "")
    appcode = cfg.get("loc_appcode", "")

    print("gateway :", gateway or "(未配置)")
    print("appcode :", mask(appcode))
    if args.check:
        return 0 if gateway and appcode else 1
    if not gateway or not appcode:
        print("请先在 res/car/api.cfg 填 loc_gateway 和 loc_appcode")
        return 1

    if bool(args.bts) == bool(args.macs):
        print("必须且只能给 --bts 或 --macs 其中一个")
        return 1

    form = {
        "imei": args.imei,
        "ctime": str(int(time.time())),
        "coor": args.coor,
    }
    if args.bts:
        form["accesstype"] = "0"
        form["bts"] = args.bts
    else:
        form["accesstype"] = "1"
        form["macs"] = args.macs

    data = urllib.parse.urlencode(form).encode("utf-8")
    req = urllib.request.Request(
        "https://%s/location/baidu/iot" % gateway,
        data=data,
        headers={
            "Authorization": "APPCODE %s" % appcode,
            "Content-Type": "application/x-www-form-urlencoded",
        },
        method="POST",
    )

    t0 = time.time()
    try:
        with urllib.request.urlopen(req, timeout=20) as resp:
            body = resp.read().decode("utf-8", "replace")
            status = resp.status
    except urllib.error.HTTPError as e:
        body = e.read().decode("utf-8", "replace")
        status = e.code
    except Exception as e:
        print("请求失败:", type(e).__name__, e)
        return 2

    print("HTTP %d  %.2fs" % (status, time.time() - t0))
    try:
        obj = json.loads(body)
        print(json.dumps(obj, ensure_ascii=False, indent=2))
    except Exception:
        print(body[:800])
        return 2

    if obj.get("code") == 200 and isinstance(obj.get("data"), dict) \
            and obj["data"].get("error") == 0:
        print("定位成功:", obj["data"].get("location"),
              obj["data"].get("province", ""),
              obj["data"].get("city", ""),
              obj["data"].get("district", ""))
        return 0
    print("定位失败，见上面返回")
    return 2


if __name__ == "__main__":
    sys.exit(main())
