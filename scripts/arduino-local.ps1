# Activar en esta consola la CLI aislada del proyecto, si existe.
$localTools = Join-Path (Split-Path -Parent $PSScriptRoot) '.tools'
$localCli = Join-Path $localTools 'cli'
if (Test-Path -LiteralPath (Join-Path $localCli 'arduino-cli.exe')) {
    if (($env:PATH -split ';')[0] -ne $localCli) {
        $env:PATH = "$localCli;$env:PATH"
    }
    # Ruta corta para las búsquedas de cabeceras del GCC del ESP32 en Windows.
    $env:ARDUINO_DIRECTORIES_DATA = Join-Path $env:USERPROFILE '.arduino-token/data'
    $env:ARDUINO_DIRECTORIES_DOWNLOADS = Join-Path $localTools 'downloads'
    $env:ARDUINO_DIRECTORIES_USER = Join-Path $localTools 'sketchbook'
    $env:ARDUINO_BUILD_CACHE_PATH = Join-Path $localTools 'cache'
    $env:ARDUINO_BOARD_MANAGER_ADDITIONAL_URLS = 'https://espressif.github.io/arduino-esp32/package_esp32_index.json'
}
