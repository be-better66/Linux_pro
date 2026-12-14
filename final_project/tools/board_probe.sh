#!/bin/sh
# ============================================================
#  GEC6818 上板环境自检（busybox sh 兼容）
#
#  用法：
#     tftp -g -r board_probe.sh 192.168.1.3
#     sh board_probe.sh                # 默认查 wlan0，输出 /tmp/board_probe.txt
#     sh board_probe.sh wlan1          # 指定无线网卡
#     sh board_probe.sh wlan0 /root/p.txt
#
#  说明：只读检查，不修改系统；需要 root 才能扫 WiFi。
#  结果同时打印到屏幕并写入文件，把文件发回来即可。
# ============================================================

WLAN=${1:-wlan0}
OUT=${2:-/tmp/board_probe.txt}

: > "$OUT" 2>/dev/null || OUT=/dev/null

section() {
    printf '\n==== %s ====\n' "$1"
    printf '\n==== %s ====\n' "$1" >> "$OUT" 2>/dev/null
}

log() {
    printf '%s\n' "$*"
    printf '%s\n' "$*" >> "$OUT" 2>/dev/null
}

ok()   { log "[ OK ] $*"; }
warn() { log "[WARN] $*"; }
bad()  { log "[FAIL] $*"; }

has() { command -v "$1" >/dev/null 2>&1; }

# ------------------------------------------------------------
section "0 基本信息"
log "时间     : $(date 2>/dev/null)"
log "内核     : $(uname -a 2>/dev/null)"
log "架构     : $(uname -m 2>/dev/null)"
log "主机名   : $(uname -n 2>/dev/null)"
log "用户     : $(id -un 2>/dev/null) (uid=$(id -u 2>/dev/null))"
log "内存     : $(grep MemTotal /proc/meminfo 2>/dev/null)"
log "存储："
df 2>/dev/null | head -n 8 | while read -r line; do log "  $line"; done

YEAR=$(date +%Y 2>/dev/null)
if [ -n "$YEAR" ] && [ "$YEAR" -lt 2020 ] 2>/dev/null; then
    bad "系统时间是 $YEAR 年：HTTPS 会因证书未生效而失败，先校时（ntpdate/rdate/手动 date）"
else
    ok "系统时间看起来正常（$YEAR 年）"
fi

if [ "$(id -u 2>/dev/null)" = "0" ]; then
    ok "当前是 root"
else
    warn "不是 root：WiFi 扫描、GPIO export 可能失败"
fi

# ------------------------------------------------------------
section "1 显示 / 触摸"
if [ -e /dev/fb0 ]; then
    ok "/dev/fb0 存在"
    ls -l /dev/fb0 2>/dev/null | while read -r line; do log "  $line"; done
    BPP=$(cat /sys/class/graphics/fb0/bits_per_pixel 2>/dev/null)
    SIZE=$(cat /sys/class/graphics/fb0/virtual_size 2>/dev/null)
    log "  bpp=$BPP  virtual_size=$SIZE"
    [ "$BPP" = "32" ] && ok "32bpp，符合 carmode 预期" || bad "不是 32bpp，lcd.c 需要改"
else
    bad "/dev/fb0 不存在：检查 framebuffer 驱动"
fi

if has fuser; then
    BUSY=$(fuser /dev/fb0 2>/dev/null)
    [ -n "$BUSY" ] && warn "/dev/fb0 被占用：$BUSY（原厂 iot 进程会抢占屏幕）" \
                   || ok "/dev/fb0 没有被其他进程占用"
fi

FOUND_EV=0
for f in /dev/input/event*; do
    [ -e "$f" ] || continue
    FOUND_EV=1
    log "  $f"
done
[ "$FOUND_EV" = "1" ] && ok "找到输入设备" || bad "没有 /dev/input/event*"
[ -f /proc/bus/input/devices ] && log "  input devices: $(grep -c '^N:' /proc/bus/input/devices 2>/dev/null) 个"

# ------------------------------------------------------------
section "2 网络"
log "接口："
if has ip; then
    ip addr 2>/dev/null | while read -r line; do log "  $line"; done
    log "路由："
    ip route 2>/dev/null | while read -r line; do log "  $line"; done
else
    ifconfig -a 2>/dev/null | while read -r line; do log "  $line"; done
    log "路由："
    route -n 2>/dev/null | while read -r line; do log "  $line"; done
fi

log "DNS (/etc/resolv.conf)："
cat /etc/resolv.conf 2>/dev/null | while read -r line; do log "  $line"; done

if ping -c 1 -W 2 223.5.5.5 >/dev/null 2>&1; then
    ok "能 ping 通 223.5.5.5（有外网）"
else
    bad "ping 223.5.5.5 失败：没有外网或网关不对"
fi

if ping -c 1 -W 3 api.seniverse.com >/dev/null 2>&1; then
    ok "DNS 能解析 api.seniverse.com"
else
    warn "api.seniverse.com 解析失败（天气会不可用）"
fi

if ping -c 1 -W 3 jmyjdwbdb.market.alicloudapi.com >/dev/null 2>&1; then
    ok "DNS 能解析 jmyjdwbdb.market.alicloudapi.com"
else
    warn "定位域名解析失败（定位会不可用）"
fi

# ------------------------------------------------------------
section "3 WiFi（定位方案的关键）"
if [ -d "/sys/class/net/$WLAN" ]; then
    ok "无线网卡 $WLAN 存在"
    log "  operstate: $(cat /sys/class/net/$WLAN/operstate 2>/dev/null)"
else
    warn "/sys/class/net/$WLAN 不存在；用 'ip addr' 或 'ifconfig -a' 看真实网卡名"
fi

SCAN_N=0
SCAN_TOOL=""

# 优先 wpa_cli（但必须 wpa_supplicant 正在跑），否则退回 iwlist / iw
WPA_OK=0
if has wpa_cli; then
    if wpa_cli -i "$WLAN" status >/dev/null 2>&1; then
        WPA_OK=1
    else
        warn "wpa_cli 存在但 wpa_supplicant 没在 $WLAN 上运行，尝试 iwlist/iw"
    fi
fi

if [ "$WPA_OK" = "1" ]; then
    SCAN_TOOL="wpa_cli"
    wpa_cli -i "$WLAN" scan >/dev/null 2>&1
    sleep 2
    SCAN_N=$(wpa_cli -i "$WLAN" scan_results 2>/dev/null | grep -vc '^bssid')
    log "  wpa_cli scan_results 条数: $SCAN_N"
    wpa_cli -i "$WLAN" scan_results 2>/dev/null | grep -v '^bssid' | head -n 5 | while read -r line; do
        log "    $line"
    done
elif has iwlist; then
    SCAN_TOOL="iwlist"
    SCAN_N=$(iwlist "$WLAN" scan 2>/dev/null | grep -c 'Address:')
    log "  iwlist scan Address 条数: $SCAN_N"
    iwlist "$WLAN" scan 2>/dev/null | grep 'Address:' | head -n 5 | while read -r line; do
        log "    $line"
    done
elif has iw; then
    SCAN_TOOL="iw"
    SCAN_N=$(iw dev "$WLAN" scan 2>/dev/null | grep -c '^BSS')
    log "  iw scan BSS 条数: $SCAN_N"
else
    bad "没有可用的扫描方式（wpa_cli+supplicant / iwlist / iw 都没有）"
    log "  安装：找厂商要 wireless-tools / iw，或确认 wpa_supplicant 已启动"
fi

if [ "$SCAN_N" -ge 2 ] 2>/dev/null; then
    ok "扫描到 $SCAN_N 个 AP（满足阿里云定位 >=2 的要求），工具=$SCAN_TOOL"
elif [ "$SCAN_N" -ge 1 ] 2>/dev/null; then
    warn "只扫描到 $SCAN_N 个 AP：阿里云定位要求 >=2，先换到有多个 AP 的环境再试"
else
    bad "一个 AP 都没扫到：定位大概率不可用（检查网卡/驱动/root/是否 scan 被禁）"
fi

# ------------------------------------------------------------
section "4 HTTPS 能力"
for f in /usr/bin/curl /bin/curl /usr/bin/wget /bin/wget /usr/bin/openssl /bin/openssl \
         /usr/lib/libcurl.so.4 /usr/lib/libcurl.so /lib/libcurl.so.4 \
         /usr/lib/libssl.so /lib/libssl.so.1.1 /lib/libcrypto.so.1.1 \
         /etc/ssl/certs/ca-certificates.crt /etc/ssl/cert.pem /etc/pki/tls/certs/ca-bundle.crt; do
    if [ -e "$f" ]; then
        log "  YES $f"
    else
        log "  no  $f"
    fi
done

has curl && log "  curl: $(curl --version 2>/dev/null | head -n 1)"
has wget && log "  wget: $(wget --version 2>/dev/null | head -n 1)"
has openssl && log "  openssl: $(openssl version 2>/dev/null)"

if has curl; then
    ok "板上有 curl，可用 CAR_TLS=sh 方案（popen 调 curl）"
else
    warn "板上没有 curl：HTTPS 需要交叉编译 libcurl/mbedTLS，或走局域网中转"
fi

CA_OK=0
for f in /etc/ssl/certs/ca-certificates.crt /etc/ssl/cert.pem; do
    [ -e "$f" ] && CA_OK=1
done
[ "$CA_OK" = "1" ] && ok "有 CA 根证书" || warn "没有 CA 根证书：需自带 res/cert/cacert.pem（或临时关闭校验）"

# ------------------------------------------------------------
section "5 GPIO / PWM / 串口（转速）"
if [ -d /sys/class/gpio ]; then
    ok "/sys/class/gpio 存在"
    [ -w /sys/class/gpio/export ] && ok "export 可写" || bad "export 不可写（权限或内核未开 GPIO_SYSFS）"
    cat /sys/class/gpio/gpiochip*/base 2>/dev/null | while read -r b; do
        log "  gpiochip base=$b"
    done
    N=$(ls -d /sys/class/gpio/gpio[0-9]* 2>/dev/null | wc -l)
    log "  已导出的 gpio 数量: $N"
else
    bad "/sys/class/gpio 不存在：GPIO 源不可用，改用 file/serial 源"
fi

if [ -d /sys/class/pwm ]; then
    ok "/sys/class/pwm 存在（较新的内核才有）"
else
    warn "/sys/class/pwm 不存在：3.4 内核没有通用 PWM sysfs（走 F407 时由 MCU 出 PWM，不受影响）"
fi
[ -c /dev/pwm ] && log "  /dev/pwm 存在（厂商蜂鸣器专用 PWM）"

log "串口（6818 常见命名 /dev/ttySAC0~3，ttySAC0 是调试控制台，别占用）："
SER_N=0
for f in /dev/ttyS*; do
    [ -e "$f" ] || continue
    SER_N=$((SER_N + 1))
    log "  $(ls -l "$f" 2>/dev/null)"
done
[ "$SER_N" = "0" ] && warn "没有 /dev/ttyS*：串口源不可用（F407 方案需要一路空闲串口）"

# ------------------------------------------------------------
section "6 音频 / 存储 / 进程"
has madplay && ok "有 madplay" || warn "没有 madplay，音乐页只会模拟"
[ -d /dev/snd ] && ok "/dev/snd 存在" || warn "/dev/snd 不存在"

if touch /tmp/.probe_write_test 2>/dev/null; then
    ok "/tmp 可写"
    rm -f /tmp/.probe_write_test
else
    bad "/tmp 不可写"
fi

log "进程（iot/madplay）："
ps 2>/dev/null | grep -E 'iot|madplay' | grep -v grep | while read -r line; do
    log "  $line"
done

# ------------------------------------------------------------
section "7 结论怎么用"
log "1) 时间不对 -> 先校时，否则 HTTPS 必失败"
log "2) WiFi 扫描 <2 -> 定位改成 loc_source=fixed，页面标'未定位'"
log "3) 没有 curl/CA -> 编 mbedTLS+libcurl，或走局域网中转"
log "4) 没有 /sys/class/gpio -> 转速用 file/serial 源"
log ""
log "结果文件：$OUT"
