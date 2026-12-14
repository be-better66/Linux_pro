#!/bin/sh
printf '$STOP*18\r\n' > /dev/ttySAC2
echo "STOP sent"
