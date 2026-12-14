#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""板子 SSH/SFTP 小工具（仅本机联调用）。

用法：
    python tools/board_ssh.py --password 123456 --cmd "uname -a"
    python tools/board_ssh.py --password 123456 --put local.bin /tmp/local.bin
    python tools/board_ssh.py --password 123456 --get /tmp/x.txt local.txt
"""

import argparse
import os
import shlex
import sys

import paramiko


def put_file(c, local, remote):
    with open(local, "rb") as f:
        data = f.read()
    cmd = "cat > %s" % shlex.quote(remote)
    stdin, stdout, stderr = c.exec_command(cmd, timeout=60)
    stdin.write(data)
    stdin.channel.shutdown_write()
    rc = stdout.channel.recv_exit_status()
    if rc != 0:
        raise RuntimeError("put failed rc=%d: %s" %
                           (rc, stderr.read().decode("utf-8", "replace")))
    return len(data)


def get_file(c, remote, local):
    stdin, stdout, stderr = c.exec_command("cat %s" % shlex.quote(remote),
                                           timeout=60)
    data = stdout.read()
    rc = stdout.channel.recv_exit_status()
    if rc != 0:
        raise RuntimeError("get failed rc=%d: %s" %
                           (rc, stderr.read().decode("utf-8", "replace")))
    with open(local, "wb") as f:
        f.write(data)
    return len(data)


def connect(host, user, password):
    c = paramiko.SSHClient()
    c.set_missing_host_key_policy(paramiko.AutoAddPolicy())
    c.connect(host, port=22, username=user, password=password,
              timeout=8, banner_timeout=8, auth_timeout=8,
              allow_agent=False, look_for_keys=False)
    return c


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--host", default="192.168.137.194")
    ap.add_argument("--user", default="root")
    ap.add_argument("--password", default=os.environ.get("BOARD_PASS", ""))
    ap.add_argument("--empty", action="store_true", help="try empty password")
    ap.add_argument("--cmd")
    ap.add_argument("--put", nargs=2, metavar=("LOCAL", "REMOTE"))
    ap.add_argument("--get", nargs=2, metavar=("REMOTE", "LOCAL"))
    args = ap.parse_args()

    if not args.password and not args.empty:
        print("need --password or BOARD_PASS or --empty")
        return 2

    try:
        c = connect(args.host, args.user, args.password)
    except Exception as e:
        print("CONNECT FAIL:", type(e).__name__, e)
        return 1

    try:
        if args.put:
            n = put_file(c, args.put[0], args.put[1])
            print("PUT OK:", args.put[1], n, "bytes")
        if args.get:
            n = get_file(c, args.get[0], args.get[1])
            print("GET OK:", args.get[1], n, "bytes")
        if args.cmd:
            stdin, stdout, stderr = c.exec_command(args.cmd, timeout=30)
            out = stdout.read().decode("utf-8", "replace")
            err = stderr.read().decode("utf-8", "replace")
            rc = stdout.channel.recv_exit_status()
            sys.stdout.write(out)
            if err:
                sys.stderr.write(err)
            print("EXIT:", rc)
            return rc
    finally:
        c.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
