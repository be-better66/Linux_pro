#!/bin/sh
{
  echo "PATH=$PATH"
  ls -l /usr/local/arm
  find /usr/local/arm -maxdepth 4 -type f -name 'arm-linux-gcc' 2>/dev/null
  find /usr/local/arm -maxdepth 3 -type d 2>/dev/null | head -30
} >/tmp/toolchain2.txt 2>&1
