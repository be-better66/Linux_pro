#!/bin/sh
{
  echo "PATH=$PATH"
  command -v arm-linux-gcc || true
  ls -d /usr/local/arm* /opt/*arm* /usr/local/*arm* 2>/dev/null || true
  find /usr/local /opt /home /usr -maxdepth 4 -name 'arm-linux-gcc' 2>/dev/null | head -10
} >/tmp/toolchain.txt 2>&1
