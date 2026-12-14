#!/bin/sh
rm -f /tmp/n.pcm
arecord -D hw:0,0 -d10 -c2 -r48000 -traw -fS16_LE /tmp/n.pcm &
PID=$!
sleep 2
echo "--- status ---"
cat /proc/asound/card0/pcm0c/sub0/status 2>&1
echo "--- hw_params ---"
cat /proc/asound/card0/pcm0c/sub0/hw_params 2>&1
echo "--- file ---"
ls -l /tmp/n.pcm 2>&1
kill $PID 2>/dev/null
wait $PID 2>/dev/null
echo "--- after kill ---"
ls -l /tmp/n.pcm 2>&1
