#!/bin/sh
rm -f /tmp/n1.pcm /tmp/m1.raw
arecord -D hw:0,0 -d10 -c2 -r48000 -traw -fS16_LE /tmp/n1.pcm 2>/dev/null &
PID=$!
sleep 1
kill $PID 2>/dev/null
wait $PID 2>/dev/null
echo "native:"
ls -l /tmp/n1.pcm
sh /tmp/pcm48to16.sh /tmp/n1.pcm /tmp/m1.raw
echo "converted:"
ls -l /tmp/m1.raw
od -An -tu1 -N8 /tmp/m1.raw
