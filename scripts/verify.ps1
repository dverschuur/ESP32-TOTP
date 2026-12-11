param([switch]$Fase0, [switch]$Fase1, [switch]$Fase3)

$ErrorActionPreference = 'Stop'
$exitCode = 0
function Invoke-Check([string]$Program, [string[]]$Arguments) {
    Write-Host "> $Program $Arguments"
    try {
        & $Program @Arguments
        if ($LASTEXITCODE -ne 0) {
            $script:exitCode = $LASTEXITCODE
            Write-Warning "Fallo con codigo $LASTEXITCODE."
        }
    } catch {
        $script:exitCode = 1
        Write-Warning $_.Exception.Message
    }
}

Push-Location (Split-Path -Parent $PSScriptRoot)
try {
    . "$PSScriptRoot/arduino-local.ps1"
    $esp32 = 'esp32:esp32:esp32da'
    $mega = 'arduino:avr:mega:cpu=atmega2560'
    Invoke-Check 'arduino-cli' @('compile', '--fqbn', $esp32, 'firmware_esp32')
    Invoke-Check 'arduino-cli' @('compile', '--fqbn', $mega, 'firmware_mega')
    Invoke-Check '.\.venv\Scripts\python.exe' @('-m', 'pytest', '-q')
    if ($Fase0) {
        foreach ($name in 'totp_uart', 'perifericos_esp32') {
            Invoke-Check 'arduino-cli' @('compile', '--fqbn', $esp32, "tests/diagnostics/esp32/$name")
        }
        foreach ($name in 'lcd_uart', 'perifericos_mega') {
            Invoke-Check 'arduino-cli' @('compile', '--fqbn', $mega, "tests/diagnostics/mega/$name")
        }
    }
    if ($Fase1) {
        # Preparar un sketch autónomo con copias del código que se está compilando.
        $diagnostic = 'build/crypto_fase1'
        New-Item -ItemType Directory -Path $diagnostic -Force | Out-Null
        Copy-Item -LiteralPath 'tests/diagnostics/esp32/crypto_fase1/crypto_fase1.ino' -Destination $diagnostic
        foreach ($name in 'config.h', 'crypto.h', 'crypto.cpp', 'crypto_backend.h', 'crypto_mbedtls.cpp', 'rtc.h') {
            Copy-Item -LiteralPath "firmware_esp32/$name" -Destination $diagnostic
        }
        Invoke-Check 'arduino-cli' @('compile', '--fqbn', $esp32, $diagnostic)
    }
    if ($Fase3) {
        Invoke-Check 'arduino-cli' @('compile', '--fqbn', $esp32,
            '--build-property', 'compiler.cpp.extra_flags=-DTOKEN_DIAGNOSTIC_CORES',
            '--output-dir', 'build/fase3_cores', 'firmware_esp32')
    }
} finally {
    Pop-Location
}
exit $exitCode
