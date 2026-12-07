param([string]$Action = 'build', [string]$Port = 'COM3', [int]$Jobs = 2)

$env:IDF_TOOLS_PATH = 'C:\Espressif\tools'
$env:PATH = "C:\Espressif\python311;" + $env:PATH
$env:PIP_CERT = 'C:\Espressif\dl\winroots.pem'
$env:REQUESTS_CA_BUNDLE = 'C:\Espressif\dl\winroots.pem'
$env:SSL_CERT_FILE = 'C:\Espressif\dl\winroots.pem'
. C:\Espressif\frameworks\esp-idf-v5.4.5\export.ps1 *> "$PSScriptRoot\export.log"

Set-Location $PSScriptRoot
$log = "$PSScriptRoot\build.log"

# По-нисък приоритет, за да не натоварва компютъра
(Get-Process -Id $PID).PriorityClass = 'BelowNormal'

if ($Action -eq 'build') {
    if (-not (Test-Path build)) {
        idf.py set-target esp32 *> $log
    }
    idf.py reconfigure *>> $log
    # Ограничен брой паралелни задачи
    ninja -C build -j $Jobs *>> $log
    "BUILD EXIT: $LASTEXITCODE" | Add-Content $log
}
elseif ($Action -eq 'flash') {
    idf.py -p $Port flash monitor
}
