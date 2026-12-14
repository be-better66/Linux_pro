#!/bin/sh
# 在 6818 板子上启动/重启 carmode
cd /root/carmode || exit 1

if pidof carmode >/dev/null 2>&1; then
    echo "carmode 已在运行: $(pidof carmode)"
    exit 0
fi

nohup ./carmode >/tmp/carmode.log 2>&1 &
echo $! >/tmp/carmode.pid
sleep 1
echo "carmode started: $(cat /tmp/carmode.pid)"
echo "日志: tail -f /tmp/carmode.log"
