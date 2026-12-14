#!/bin/sh
export PATH=/usr/local/arm/5.4.0/usr/bin:$PATH
cd /mnt/hgfs/share/stage_project/Linux_pro/stage_project || exit 1
make clean >/tmp/carmode_build.log 2>&1
make -j4 CROSS_COMPILE=arm-linux- >>/tmp/carmode_build.log 2>&1
echo $? >/tmp/carmode_build.rc
