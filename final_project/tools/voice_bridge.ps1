param(
    [string]$BoardIp = "192.168.137.194",
    [int]$Port = 9000,
    [switch]$Check,
    [string]$Send = ""
)

# Windows 自带中文语音识别 -> UDP -> GEC6818 voice_service
# 用法：
#   powershell -ExecutionPolicy Bypass -File tools\voice_bridge.ps1 -BoardIp 192.168.137.194
#   powershell -ExecutionPolicy Bypass -File tools\voice_bridge.ps1 -Check
#   powershell -ExecutionPolicy Bypass -File tools\voice_bridge.ps1 -Send "OPEN"

Add-Type -AssemblyName System.Speech

$culture = [System.Globalization.CultureInfo]::GetCultureInfo("zh-CN")
$recognizers = [System.Speech.Recognition.SpeechRecognitionEngine]::InstalledRecognizers()
$zh = $recognizers | Where-Object { $_.Culture.Name -eq "zh-CN" }

if (-not $zh) {
    Write-Host "没有中文语音识别器（zh-CN）。请在 Windows 设置里安装中文语音识别。"
    exit 1
}

if ($Check) {
    Write-Host "Chinese recognizer: $($zh.Name)"
    Write-Host "Board target: $BoardIp`:$Port"
    Write-Host "Grammar: 开灯 / 关灯 / 打开灯 / 关闭灯 / 灯亮 / 灯灭 / 切换灯"
    exit 0
}

$udp = New-Object System.Net.Sockets.UdpClient

function Send-Cmd([string]$text) {
    $bytes = [System.Text.Encoding]::UTF8.GetBytes($text)
    [void]$udp.Send($bytes, $bytes.Length, $BoardIp, $Port)
    Write-Host ("[{0}] -> {1}:{2}  {3}" -f (Get-Date -Format "HH:mm:ss"), $BoardIp, $Port, $text)
}

if ($Send -ne "") {
    Send-Cmd $Send
    exit 0
}

$rec = New-Object System.Speech.Recognition.SpeechRecognitionEngine $culture
$choices = New-Object System.Speech.Recognition.Choices
$choices.Add([string[]]@("开灯", "关灯", "打开灯", "关闭灯", "灯亮", "灯灭", "切换灯"))
$builder = New-Object System.Speech.Recognition.GrammarBuilder
$builder.Append($choices)
$grammar = New-Object System.Speech.Recognition.Grammar $builder
$rec.LoadGrammar($grammar)
$rec.SetInputToDefaultAudioDevice()

Write-Host "语音桥已启动：对麦克风说“开灯 / 关灯 / 切换灯”"
Write-Host "板子 $BoardIp`:$Port，Ctrl+C 退出"

while ($true) {
    $result = $rec.Recognize([TimeSpan]::FromSeconds(5))
    if ($null -eq $result) {
        continue
    }
    $text = $result.Text
    $cmd = "OPEN"
    if ($text -match "关|灭") {
        $cmd = "CLOSE"
    } elseif ($text -match "切换") {
        $cmd = "TOGGLE"
    }
    Write-Host ("识别: {0}  ->  {1}" -f $text, $cmd)
    Send-Cmd $cmd
}
