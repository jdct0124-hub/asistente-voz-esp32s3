# Compila (y si se da -Puerto, graba) el firmware con el perfil elegido.
#
#   powershell -File tools\compilar.ps1 -Perfil voz                 # sin LLM (lo que era la v3)
#   powershell -File tools\compilar.ps1 -Perfil llm -Puerto COM5    # con Jarvis, y lo graba
#   powershell -File tools\compilar.ps1 -Perfil voz -Servicio       # con /audio.wav (solo banco)
#   powershell -File tools\compilar.ps1 -Perfil voz -Firmar         # ademas crea el .avota (OTA)
#
# Usa el arduino-cli del IDE y --jobs 1: con poca RAM libre, varios
# compiladores a la vez hacen que Windows mate la compilacion.
# Las versiones exactas del core y de las librerias estan en sketch.yaml
# (y las instala igual la integracion continua, .github/workflows/ci.yml).
param(
    [Parameter(Mandatory = $true)][ValidateSet('voz', 'llm')][string]$Perfil,
    [string]$Puerto = '',
    [switch]$Servicio,
    [switch]$Firmar
)
$ErrorActionPreference = 'Stop'
$cli = 'C:\Program Files\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe'
$sketch = Split-Path -Parent $PSScriptRoot
$fqbn = 'esp32:esp32:esp32s3:PSRAM=opi,CDCOnBoot=default,FlashSize=16M,PartitionScheme=app3M_fat9M_16MB'
$build = Join-Path $env:LOCALAPPDATA "Temp\av5$Perfil"
$conLlm = if ($Perfil -eq 'llm') { 1 } else { 0 }
$servicio = if ($Servicio) { 1 } else { 0 }
$flags = "compiler.cpp.extra_flags=-DCON_LLM=$conLlm -DMODO_SERVICIO=$servicio"

$args = @('compile', '--jobs', '1', '--fqbn', $fqbn, '--build-path', $build, '--build-property', $flags)
if ($Puerto) { $args += @('--upload', '--port', $Puerto) }
& $cli @args $sketch
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$bin = Join-Path $build ((Split-Path -Leaf $sketch) + '.ino.bin')
Write-Host "Firmware: $bin"
if ($Firmar) {
    python (Join-Path $PSScriptRoot 'firmar_ota.py') firmar $bin --perfil $Perfil
}
