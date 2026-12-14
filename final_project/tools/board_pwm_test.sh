#!/bin/sh
stty -F /dev/ttySAC2 115200 raw -echo
printf '$PWM,100*57\r\n' > /dev/ttySAC2
sleep 1
timeout -t 2 cat /dev/ttySAC2 | tail -10
printf '$STOP*18\r\n' > /dev/ttySAC2
echo "STOP sent"
