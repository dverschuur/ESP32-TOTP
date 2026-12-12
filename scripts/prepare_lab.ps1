$ErrorActionPreference = 'Stop'
Push-Location (Split-Path -Parent $PSScriptRoot)
try {
    $repo = (Get-Location).Path
    $revision = git rev-parse HEAD
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

    # Empacar archivos del proyecto mediante una lista de fuentes y documentos.
    $tracked = git ls-files -- firmware_esp32 firmware_mega cliente_python tests
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    $sources = @($tracked | Where-Object {
        $_ -match '\.(ino|cpp|h|py|txt)$' -and $_ -notmatch '\.private\.'
    })
    $sources += @(
        '.gitignore', 'AGENTS.md', 'README.md', 'plan.md',
        'scripts/verify.ps1', 'scripts/arduino-local.ps1', 'scripts/prepare_lab.ps1',
        'documentacion/entorno.md', 'documentacion/laboratorio.md',
        'documentacion/preparacion_laboratorio.md', 'documentacion/informe.md',
        'documentacion/diagramas/conexiones.md',
        'documentacion/diagramas/esquema_electrico.md'
    )
    $treeState = git status --porcelain
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

    $stamp = [DateTime]::UtcNow.ToString('yyyyMMdd-HHmmssfff')
    $bundle = Join-Path $repo "build/fase6/laboratorio-$stamp"
    if (Test-Path -LiteralPath $bundle) { throw 'Ya existe un paquete con ese identificador.' }
    $binaries = Join-Path $bundle 'binarios'
    $sourceDir = Join-Path $bundle 'fuentes'
    New-Item -ItemType Directory -Path $binaries | Out-Null
    & "$PSScriptRoot/verify.ps1" -Fase0 -Fase1 -Fase3 -OutputRoot $binaries 6>&1 |
        Tee-Object -FilePath (Join-Path $bundle 'VERIFICACION.txt')
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

    foreach ($path in ($sources | Sort-Object -Unique)) {
        $destination = Join-Path $sourceDir $path
        New-Item -ItemType Directory -Path (Split-Path -Parent $destination) -Force | Out-Null
        Copy-Item -LiteralPath $path -Destination $destination
    }
    $encoding = [Text.UTF8Encoding]::new($false)
    $state = if ($treeState) { 'con cambios locales' } else { 'limpio' }
    $info = @(
        "Revision base $revision",
        "Estado del arbol al iniciar $state",
        "Fecha UTC $stamp",
        'ESP32 esp32:esp32:esp32da',
        'Mega arduino:avr:mega:cpu=atmega2560',
        'Consultar fuentes/documentacion/entorno.md para las dependencias.',
        'Compilado sin cargar placas. Consultar fuentes/documentacion/preparacion_laboratorio.md.'
    )
    [IO.File]::WriteAllLines((Join-Path $bundle 'COMPILACION.txt'), [string[]]$info, $encoding)
    $checksums = @(Get-ChildItem -LiteralPath $bundle -File -Recurse -Force |
        Sort-Object FullName | ForEach-Object {
            $relative = $_.FullName.Substring($bundle.Length + 1).Replace('\', '/')
            $hash = (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
            "$hash  $relative"
        })
    [IO.File]::WriteAllLines((Join-Path $bundle 'SHA256SUMS.txt'), [string[]]$checksums, $encoding)
    Compress-Archive -LiteralPath $bundle -DestinationPath "$bundle.zip"
    Write-Host "Paquete verificado: $bundle.zip"
} finally {
    Pop-Location
}
