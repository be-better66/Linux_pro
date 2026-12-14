#!/bin/sh
for i in 1 2 3 4 5; do
    p=/sys/class/leds/led$i
    echo "led$i max=$(cat $p/max_brightness 2>/dev/null) cur=$(cat $p/brightness 2>/dev/null)"
done

echo 1 > /sys/class/leds/led2/brightness
echo "led2 after on: $(cat /sys/class/leds/led2/brightness)"
sleep 1
echo 0 > /sys/class/leds/led2/brightness
echo "led2 after off: $(cat /sys/class/leds/led2/brightness)"
