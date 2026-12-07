$env:IDF_TOOLS_PATH = 'C:\Espressif\tools'
$env:PATH = "C:\Espressif\python311;" + $env:PATH
. C:\Espressif\frameworks\esp-idf-v5.4.5\export.ps1 *> "$PSScriptRoot\export.log"

Set-Location "$PSScriptRoot\build"
# bootloader @0x1000, partition table @0x8000, приложение @0x10000 -> един файл от адрес 0x0
python -m esptool --chip esp32 merge_bin -o "$PSScriptRoot\full.bin" "@flash_args" *> "$PSScriptRoot\merge.log"
"MERGE EXIT: $LASTEXITCODE" | Add-Content "$PSScriptRoot\merge.log"
Get-Content "$PSScriptRoot\build\flash_args" | Add-Content "$PSScriptRoot\merge.log"
