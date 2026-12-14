#!/bin/sh
ls -l /usr/local/arm/5.4.0/usr/bin | grep -E 'gcc|lipo' | head -10 >/tmp/toolchain3.txt 2>&1
