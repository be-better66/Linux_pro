param(
    [string]$Out = (Join-Path $PSScriptRoot '..\docs\figures\system_architecture.png')
)

Add-Type -AssemblyName System.Drawing

$W = 1800
$H = 1100
$bmp = New-Object System.Drawing.Bitmap $W, $H
$g = [System.Drawing.Graphics]::FromImage($bmp)
$g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
$g.TextRenderingHint = [System.Drawing.Text.TextRenderingHint]::ClearTypeGridFit
$g.Clear([System.Drawing.ColorTranslator]::FromHtml('#F5F7FA'))

function C([string]$hex) { [System.Drawing.ColorTranslator]::FromHtml($hex) }

function F([float]$size, [bool]$bold = $false) {
    $style = [System.Drawing.FontStyle]::Regular
    if ($bold) { $style = [System.Drawing.FontStyle]::Bold }
    New-Object System.Drawing.Font('Microsoft YaHei', $size, $style, [System.Drawing.GraphicsUnit]::Pixel)
}

function T([float]$x, [float]$y, [string]$text, [float]$size, [string]$hex, [bool]$bold = $false) {
    $font = F $size $bold
    $brush = New-Object System.Drawing.SolidBrush (C $hex)
    $g.DrawString($text, $font, $brush, $x, $y)
}

function TC([float]$cx, [float]$y, [string]$text, [float]$size, [string]$hex, [bool]$bold = $false) {
    $font = F $size $bold
    $sz = $g.MeasureString($text, $font)
    T ($cx - $sz.Width / 2) $y $text $size $hex $bold
}

function Lines([float]$x, [float]$y, [string[]]$arr, [float]$size, [string]$hex, [float]$lh) {
    for ($i = 0; $i -lt $arr.Count; $i++) {
        T $x ($y + $i * $lh) $arr[$i] $size $hex $false
    }
}

function RoundPath([float]$x, [float]$y, [float]$w, [float]$h, [float]$r) {
    $p = New-Object System.Drawing.Drawing2D.GraphicsPath
    $d = $r * 2
    $p.AddArc($x, $y, $d, $d, 180, 90)
    $p.AddArc($x + $w - $d, $y, $d, $d, 270, 90)
    $p.AddArc($x + $w - $d, $y + $h - $d, $d, $d, 0, 90)
    $p.AddArc($x, $y + $h - $d, $d, $d, 90, 90)
    $p.CloseFigure()
    return $p
}

function Box([float]$x, [float]$y, [float]$w, [float]$h, [string]$fill, [string]$border, [float]$r = 12, [float]$bw = 1.5) {
    $p = RoundPath $x $y $w $h $r
    $b = New-Object System.Drawing.SolidBrush (C $fill)
    $pen = New-Object System.Drawing.Pen (C $border), $bw
    $g.FillPath($b, $p)
    $g.DrawPath($pen, $p)
}

function Head([float]$x, [float]$y, [float]$ang, [string]$hex, [float]$size = 10) {
    $a1 = $ang + 0.45
    $a2 = $ang - 0.45
    $p1 = [System.Drawing.PointF]::new([float]($x - $size * [Math]::Cos($a1)), [float]($y - $size * [Math]::Sin($a1)))
    $p2 = [System.Drawing.PointF]::new([float]($x - $size * [Math]::Cos($a2)), [float]($y - $size * [Math]::Sin($a2)))
    $tip = [System.Drawing.PointF]::new([float]$x, [float]$y)
    $b = New-Object System.Drawing.SolidBrush (C $hex)
    $g.FillPolygon($b, [System.Drawing.PointF[]]@($p1, $p2, $tip))
}

function Arrow([float]$x1, [float]$y1, [float]$x2, [float]$y2, [string]$hex, [float]$w = 2, [bool]$dash = $false, [bool]$both = $false, [float]$head = 11) {
    $pen = New-Object System.Drawing.Pen (C $hex), $w
    if ($dash) { $pen.DashStyle = [System.Drawing.Drawing2D.DashStyle]::Dash }
    $g.DrawLine($pen, $x1, $y1, $x2, $y2)
    $ang = [Math]::Atan2(($y2 - $y1), ($x2 - $x1))
    Head $x2 $y2 $ang $hex $head
    if ($both) { Head $x1 $y1 ($ang + [Math]::PI) $hex $head }
}

# ============================================================
# 标题
# ============================================================
T 40 24 'GEC6818 智能座舱 · 系统架构框图' 30 '#16283E' $true
T 42 66 '云端 API ＋ 800×480 车机 UI ＋ STM32F407 实时电机控制 ｜ 最终方案 v1.0 ｜ 2026-12-08' 13 '#5C6B7A'

# ============================================================
# 顶部：数据刷新 + 云端 + 图例
# ============================================================
Box 40 110 240 98 '#EEF3F8' '#B9C7D6'
T 56 120 '数据刷新' 13 '#35506B' $true
Lines 56 146 @('天气 30 min', '定位 60 s', '语音 3 s/次', '转速 50 ms') 10.5 '#4A5A6A' 16

Box 300 110 340 98 '#E8F1FB' '#2F6DB3'
T 316 120 '阿里云 API 市场（聚美智数）' 14 '#1B3A5C' $true
Lines 316 146 @('智能硬件定位 · POST /location/baidu/iot', 'APPCODE 鉴权 · 返回 BD09 / GCJ02') 10 '#31506E' 17

Box 660 110 330 98 '#E8F1FB' '#2F6DB3'
T 676 120 '心知天气 Seniverse' 14 '#1B3A5C' $true
Lines 676 146 @('now.json / daily.json（3 天）', '明文 HTTP · 免费版 3 项') 10 '#31506E' 17

Box 1010 110 360 98 '#E8F1FB' '#2F6DB3'
T 1026 120 '语音灯（讯飞 MSC）' 14 '#1B3A5C' $true
Lines 1026 146 @('arecord 48k → 16k 单声道', 'TCP 54321 → XML id 50/51') 10 '#31506E' 17

Box 1390 110 370 98 '#F7F8FA' '#C3CCD6'
T 1406 120 '图例' 13 '#35506B' $true
Arrow 1410 152 1450 152 '#5A6B7B' 2
T 1458 143 '请求 / 控制' 9.5 '#4A5A6A'
Arrow 1410 174 1450 174 '#8E6BB5' 1.6 $true
T 1458 165 '无线扫描' 9.5 '#4A5A6A'
Arrow 1410 194 1450 194 '#5A6B7B' 2 $true $true
T 1458 185 '双向数据流' 9.5 '#4A5A6A'

# 云端总线
$busY = 232
$g.DrawLine((New-Object System.Drawing.Pen (C '#8798AA'), 2), 340, $busY, 900, $busY)
foreach ($cx in 470, 825) {
    $g.DrawLine((New-Object System.Drawing.Pen (C '#8798AA'), 1.5), $cx, 208, $cx, $busY)
}
Arrow 700 $busY 700 296 '#5A6B7B' 3
T 712 244 'HTTP（服务线程）' 10 '#4A5A6A'

# ============================================================
# 左侧外设
# ============================================================
Box 40 330 250 110 '#E9F0F7' '#6B8FB5'
T 56 340 'LCD 800×480 + 电阻触摸' 12.5 '#274A6B' $true
Lines 56 366 @('/dev/fb0', '/dev/input/event0') 10 '#4A5A6A' 17
Arrow 292 385 316 385 '#6B8FB5' 2

Box 40 470 250 116 '#F3ECF9' '#8E6BB5'
T 56 480 '周边 WiFi AP' 12.5 '#4E2F6B' $true
Lines 56 506 @('扫描 BSSID（≥ 2 个）', '定位接口的输入') 10 '#5A4A6A' 17
Arrow 292 528 316 528 '#8E6BB5' 1.6 $true

Box 40 620 250 170 '#FFF6E8' '#C98A2E'
T 56 630 '供电与共地' 12.5 '#7A4E10' $true
Lines 56 656 @('7.4 V → TB6612 VM', '5 V → F407', '3.3 V → 编码器', '所有 GND 必须共地') 10 '#6B5530' 22

# ============================================================
# GEC6818 车机
# ============================================================
Box 320 300 720 580 '#F2FBF6' '#2E7D5B' 14 2
T 336 310 'GEC6818 车机（S5P6818 · Cortex-A53 · Linux 3.4 · 800×480）' 14.5 '#1E5A40' $true
T 336 332 '主线程只画 UI ｜ 4 条服务线程异步取数 ｜ 页面只读快照' 9.5 '#4E7A66'
$g.DrawLine((New-Object System.Drawing.Pen (C '#B7D8C8'), 1.5), 336, 350, 1024, 350)

T 340 360 '表现层（页面）' 11.5 '#2E7D5B' $true
$pageX = 340, 478, 616, 754, 892
$pageT = '主页', '导航', '仪表', '语音灯', '其他页面'
$pageS = '天气卡', '定位信息', '实时转速', '开灯 / 关灯', '音乐·相册·电话'
for ($i = 0; $i -lt 5; $i++) {
    Box $pageX[$i] 380 128 68 '#DCEFE4' '#66A98A' 10
    T ($pageX[$i] + 10) 390 $pageT[$i] 12.5 '#1E5A40' $true
    T ($pageX[$i] + 10) 416 $pageS[$i] 9 '#3E6B55'
}

T 340 488 '服务层（4 个线程 + 快照锁）' 11.5 '#2E7D5B' $true
$svcX = 340, 513, 686, 859
$svcT = 'weather_service', 'loc_service', 'voice_service', 'rpm_service'
$svcS1 = '30 min 刷新', 'WiFi 扫描 + 定位', '语音 3 s/次', '串口 / 文件 / 模拟'
$svcS2 = '本地缓存', '60 s 限频', 'MSC id 50/51', '50 ms 快照'
for ($i = 0; $i -lt 4; $i++) {
    Box $svcX[$i] 508 160 76 '#E8F3EC' '#4E8F6F' 10
    T ($svcX[$i] + 8) 516 $svcT[$i] 10.5 '#1E5A40' $true
    T ($svcX[$i] + 8) 536 $svcS1[$i] 9 '#3E6B55'
    T ($svcX[$i] + 8) 552 $svcS2[$i] 9 '#3E6B55'
}

T 340 616 '基础层（HTTP / JSON / 配置 / 日志）' 11.5 '#2E7D5B' $true
$baseT = 'net_http', 'cJSON', 'car_cfg', 'log + 线程'
$baseS = 'HTTP', '解析', 'car.cfg', '加锁输出'
for ($i = 0; $i -lt 4; $i++) {
    Box $svcX[$i] 636 160 60 '#F0F6F2' '#7FA893' 10
    T ($svcX[$i] + 8) 644 $baseT[$i] 11.5 '#1E5A40' $true
    T ($svcX[$i] + 8) 668 $baseS[$i] 9 '#3E6B55'
}

T 340 724 '系统层（Linux 设备）' 11.5 '#2E7D5B' $true
$sysT = '/dev/fb0', 'wlan0', '/dev/ttySAC2', 'res/cache'
$sysS1 = '显示', 'WiFi 扫描', 'F407 串口', '天气 / 定位'
$sysS2 = '/dev/input/event0', 'netlink / iwlist', '115200 8N1', '离线也能显示'
for ($i = 0; $i -lt 4; $i++) {
    Box $svcX[$i] 744 160 96 '#EAF1F6' '#7E9BB5' 10
    T ($svcX[$i] + 8) 752 $sysT[$i] 11.5 '#274A6B' $true
    T ($svcX[$i] + 8) 774 $sysS1[$i] 9 '#3E5B6B'
    T ($svcX[$i] + 8) 792 $sysS2[$i] 9 '#3E5B6B'
}

# 层间双向箭头
foreach ($seg in @(@(452, 504), @(588, 632), @(700, 740))) {
    Arrow 680 $seg[0] 680 $seg[1] '#9BB5A6' 1.4 $false $true 7
}

# ============================================================
# STM32F407
# ============================================================
Box 1140 300 600 340 '#FFF6EA' '#D9822B' 14 2
T 1156 310 'STM32F407ZGT6（Cortex-M4 · 168 MHz）' 14 '#8A4B10' $true
T 1156 332 '实时电机控制 ｜ 捕获 + PWM + 串口' 9.5 '#A06A2A'
$g.DrawLine((New-Object System.Drawing.Pen (C '#F0CFA8'), 1.5), 1156, 350, 1724, 350)

Box 1160 372 270 72 '#FFF9F0' '#E0A45C' 10
T 1170 380 'TIM8 输入捕获' 12 '#8A4B10' $true
Lines 1170 402 @('PC6 上升沿 · 1 us 计时', '265.3 脉冲/转') 9 '#8A5A20' 16

Box 1450 372 270 72 '#FFF9F0' '#E0A45C' 10
T 1460 380 'TIM9 PWM 输出' 12 '#8A4B10' $true
Lines 1460 402 @('20 kHz · 1000 级占空比', 'TB6612 PWMA') 9 '#8A5A20' 16

Box 1160 464 270 72 '#FFF9F0' '#E0A45C' 10
T 1170 472 '转速斜坡控制' 12 '#8A4B10' $true
Lines 1170 494 @('目标 rpm ← $SPD', 'duty += err/8 · 限幅') 9 '#8A5A20' 16

Box 1450 464 270 72 '#FFF9F0' '#E0A45C' 10
T 1460 472 'USART3 协议' 12 '#8A4B10' $true
Lines 1460 494 @('115200 8N1 · 50 Hz', '校验 + 超时保护') 9 '#8A5A20' 16

T 1160 560 '265.3 脉冲/转 ｜ 50 ms 周期 ｜ 10 s 无指令自动停机' 9.5 '#A06A2A'

# ============================================================
# 执行机构
# ============================================================
Box 1140 680 600 180 '#FDEEEE' '#B94A48' 14 2
T 1156 690 '执行机构' 12 '#8E2F2F' $true

Box 1160 712 250 112 '#FFF5F5' '#D98C8C' 10
T 1170 720 'TB6612FNG  H 桥' 11.5 '#8E2F2F' $true
Lines 1170 742 @('VM 7.4 V · 峰值 3.2 A', 'AIN1 / AIN2 方向', 'PWMA 调速', 'AO1 / AO2 → 电机') 9 '#8A5050' 17

Box 1460 712 260 112 '#FFF5F5' '#D98C8C' 10
T 1470 720 'MG310 直流减速电机' 11.5 '#8E2F2F' $true
Lines 1470 742 @('霍尔编码器 AB 相', '13 PPR · 1:20.409', '空载 500 rpm') 9 '#8A5050' 17

Arrow 1290 640 1290 706 '#B94A48' 2
T 1298 660 'PWM / 方向' 9 '#8A5050'
Arrow 1412 768 1454 768 '#B94A48' 2
Arrow 1590 706 1590 644 '#B94A48' 2
T 1598 660 'A 相脉冲' 9 '#8A5050'

# ============================================================
# 串口链路
# ============================================================
Arrow 1140 515 1044 515 '#5A6B7B' 2.5
T 1046 496 '$RPM ... 50 Hz' 9 '#4A5A6A'
Arrow 1044 565 1140 565 '#5A6B7B' 2.5
T 1046 572 '$SPD 1 Hz' 9 '#4A5A6A'
T 1042 610 'UART 115200 8N1' 9 '#6B7B8B'
T 1042 624 'TX ↔ RX · 共地' 9 '#6B7B8B'

# ============================================================
# 底部说明
# ============================================================
Box 320 900 1420 110 '#FFFDF5' '#D8C58A' 12
T 336 910 '数据流与安全约束' 12.5 '#7A5E18' $true
T 336 936 '更新：天气 30 min ｜ 定位 60 s ｜ 语音 3 s/次 ｜ 转速 50 ms；断网 / 断串口时显示缓存 + 离线角标，主线程不被阻塞。' 10.5 '#6B5530'
T 336 962 '安全：7.4 V 独立供电、三块板共地；电机堵转 2 A，禁止从 5 V 取电；编码器优先供 3.3 V（接 6818 必须分压）；F407 10 s 收不到 $SPD 自动停机。' 10.5 '#6B5530'

$dir = Split-Path -Parent $Out
if (-not (Test-Path $dir)) { New-Item -ItemType Directory -Force -Path $dir | Out-Null }
$bmp.Save($Out, [System.Drawing.Imaging.ImageFormat]::Png)
$g.Dispose()
$bmp.Dispose()
"OK $Out"
