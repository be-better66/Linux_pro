#!/bin/sh
# Run inside the Ubuntu VM as user gec.
BIN=/mnt/hgfs/share/stage_project/Linux_pro/stage_project/附带语音库开发资料/robot-0919/robot/x86/bin
LOG=/tmp/msc_main.log
PID=/tmp/msc_main.pid
if [ ! -d "$BIN" ]; then
    echo "missing $BIN" >"$LOG"
    exit 1
fi

pkill -x main 2>/dev/null || true
sleep 1

echo 123456 | sudo -S date -s "2012-12-01 12:00:00" >/tmp/msc_date.log 2>&1
echo 123456 | sudo -S hwclock -w >>/tmp/msc_date.log 2>&1

cp /mnt/hgfs/share/stage_project/Linux_pro/stage_project/voice_kit/cmd.bnf "$BIN/cmd.bnf"
cd "$BIN" || exit 1
export LD_LIBRARY_PATH=../lib:$LD_LIBRARY_PATH
nohup ./main >"$LOG" 2>&1 &
echo $! >"$PID"
sleep 2
cat "$LOG"
