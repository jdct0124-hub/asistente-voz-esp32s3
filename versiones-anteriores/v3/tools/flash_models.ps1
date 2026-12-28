# Graba los modelos de WakeNet (models/srmodels.bin) en la particion "model" (0xC10000).
# Solo hace falta UNA vez (o si cambias los modelos): las subidas normales del sketch no la tocan.
#   powershell -ExecutionPolicy Bypass -File tools\flash_models.ps1 COM16
param([string]$port = "COM16")
$et = Get-ChildItem "$env:LOCALAPPDATA\Arduino15\packages\esp32\tools\esptool_py\*\esptool.exe" | Sort-Object FullName -Descending | Select-Object -First 1 -ExpandProperty FullName
$bin = Join-Path $PSScriptRoot "..\models\srmodels.bin"
& $et --chip esp32s3 --port $port --baud 921600 --before default_reset --after hard_reset write_flash 0xC10000 $bin
