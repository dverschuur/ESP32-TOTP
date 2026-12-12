# Token criptográfico ESP32 + Arduino Mega

El repositorio está en la Fase 6 de [plan.md](plan.md). El ESP32 integra la seguridad local y los enlaces seriales v1. El Mega presenta las vistas en el LCD y la matriz MAX7219. El cliente de terminal consulta estado, verifica retos HMAC, aprovisiona el token y sincroniza el RTC.

## Qué sketch corresponde a cada placa

| Placa | Sketch del firmware en desarrollo |
|---|---|
| ESP32-WROOM-DA | `firmware_esp32/firmware_esp32.ino` |
| Arduino Mega 2560 | `firmware_mega/firmware_mega.ino` |

En Arduino IDE se abre el `.ino` de la placa desde su carpeta completa. El `.ino` contiene `setup()` y `loop()`. Arduino compila también los `.cpp` del sketch y usa las declaraciones de los `.h` incluidos. El ESP32 separa criptografía, RTC y persistencia para probar su lógica en PC con sustitutos de hardware. El Mega separa el parser y los plazos de los adaptadores del LCD I²C y la matriz por SPI físico.

Para repetir el montaje de Fase 0, usar juntos `tests/diagnostics/esp32/totp_uart/totp_uart.ino` y `tests/diagnostics/mega/lcd_uart/lcd_uart.ino`. Para verificar la interfaz v1, las versiones actuales se enlazan por UART2 TX17 del ESP32 hacia UART1 RX19 del Mega. En el Mega, `LCD_ADDRESS` permite fijar la dirección del backpack y `MATRIX_TYPE` y `MATRIX_ROTATION` ajustan la matriz al módulo físico.

| Carpeta | Contenido |
|---|---|
| `tests/diagnostics/esp32/totp_uart/`, `tests/diagnostics/mega/lcd_uart/` | Copias de los sketches previos al desarrollo integrado. |
| `tests/diagnostics/esp32/perifericos_esp32/`, `tests/diagnostics/mega/perifericos_mega/` | Sketches nuevos para comprobar las API de las bibliotecas mediante compilación. |
| `tests/` | Integridad de los respaldos, pruebas C++17 del ESP32 y el Mega, y comparación de fixtures con Python. |
| `cliente_python/` | Cliente de terminal, aprovisionamiento inicial, ajuste del RTC y dependencias. |
| `documentacion/`, `docs/` | Inventario y entorno de compilación, espacio para diagramas y enunciado docente original. |
| `evidencias/laboratorio_previo/`, `evidencias/laboratorio_final/` | Espacios para evidencias reales revisadas, libres de credenciales. |

## Compilación y pruebas desde PowerShell

Desde la raíz, con Python 3.10+ y las versiones de Arduino CLI, cores y bibliotecas de [documentacion/entorno.md](documentacion/entorno.md), preparar Python una vez:

```powershell
python -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r cliente_python/requirements.txt -r cliente_python/requirements-dev.txt
```

La verificación habitual compila los dos firmwares y ejecuta pytest. El harness de Fase 1 usa g++ con C++17 y las cabeceras y biblioteca de OpenSSL del mismo toolchain (MSYS2 UCRT64 en esta PC).

```powershell
powershell -NoProfile -File scripts/verify.ps1
```

Para evaluar la Fase 0, incluir también las compilaciones de ambos respaldos y de las dos sondas de periféricos:

```powershell
powershell -NoProfile -File scripts/verify.ps1 -Fase0
```

Para compilar además el diagnóstico de mbedTLS con los módulos del ESP32, usar `-Fase1`. El script prepara un sketch autónomo en `build/crypto_fase1/` que puede abrirse en el IDE del laboratorio.

Para generar la compilación diagnóstica de los núcleos, usar `-Fase3`. Los binarios quedan en `build/fase3_cores/`. El firmware normal mantiene UART0 en protocolo v1.

El script muestra el comando de cada comprobación y termina con un código distinto de cero si falla alguna. Funciona sin puerto COM ni placas. En esta PC utiliza la copia local de Arduino CLI en `.tools/cli/`; en otra PC con Arduino CLI en PATH puede usar los cores y las bibliotecas de esa instalación.

En el laboratorio, abrir cada `.ino` de respaldo en su carpeta homónima y seleccionar **ESP32-WROOM-DA Module** o **Arduino Mega or Mega 2560 / ATmega2560** según corresponda. Para repetir la compilación de las sondas, comparar primero las versiones de los gestores de placas y bibliotecas del IDE con el inventario local. Registrar por separado las versiones y pruebas físicas del laboratorio.

## Cliente Python

Sustituye `COM12` por el puerto que corresponda y usa una carpeta local que quede fuera de cualquier repositorio Git y de servicios de sincronización.

```powershell
$tokenPort = 'COM12'
$tokenDirectory = Join-Path $env:LOCALAPPDATA 'TokenArquitectura'
New-Item -ItemType Directory -Path $tokenDirectory -Force | Out-Null
$tokenBackup = Join-Path $tokenDirectory 'token.private.json'

.\.venv\Scripts\python.exe -m cliente_python.client --port $tokenPort status
```

En un ESP32 sin aprovisionar, entra a CONFIG con el gesto de arranque e invoca uno de los dos modos. `generate` crea una semilla nueva. `import` solicita en el terminal la semilla existente sin eco. Ambos solicitan el PIN sin eco y piden una confirmación física nueva en el token.

```powershell
.\.venv\Scripts\python.exe -m cliente_python.provision --port $tokenPort --output $tokenBackup --totp-source generate
```

Para usar `import` en un aprovisionamiento inicial, elige un archivo nuevo.

```powershell
$tokenBackup = Join-Path $tokenDirectory 'token-importado.private.json'
.\.venv\Scripts\python.exe -m cliente_python.provision --port $tokenPort --output $tokenBackup --totp-source import
```

El perfil de importación es SHA1, seis dígitos y 30 s. Comprueba esos parámetros en el origen. El texto Base32 contiene la semilla y el cliente comprueba su formato y longitud. Puedes declarar el perfil conocido con `--totp-algorithm`, `--totp-digits` y `--totp-period` para que el cliente rechace parámetros incompatibles antes de abrir el puerto.

El aprovisionador guarda el archivo antes de enviar `PROVISION`. Si se pierde la respuesta, conserva el archivo y consulta `status` antes de decidir qué hacer. El campo `totp_base32` sirve para introducir la semilla en un autenticador y el archivo completo sirve para `auth`. Guarda una copia privada para recuperar ambos usos. El fichero contiene las claves en claro con permisos de acceso restringidos y el aprovisionamiento las transmite por USB. Utiliza una conexión y un entorno físicamente controlados.

Después del aprovisionamiento, desbloquea el token con su PIN. Para sincronizar, entra en CONFIG autenticado y confirma el ajuste. Para autenticar un reto, usa la sesión desbloqueada en su vista normal y responde a la indicación de confirmación.

```powershell
.\.venv\Scripts\python.exe -m cliente_python.sync_rtc --port $tokenPort
# Sal de CONFIG y desbloquea el token de nuevo antes del reto.
.\.venv\Scripts\python.exe -m cliente_python.client --port $tokenPort auth --key-file $tokenBackup
```

## Preparación del laboratorio

El [paquete de Fase 6](documentacion/preparacion_laboratorio.md) reúne los diagramas, materiales, cronograma y guion. El script `scripts/prepare_lab.ps1` compila y genera un ZIP local con fuentes, binarios y sus sumas SHA-256. El [informe preliminar](documentacion/informe.md) registra el trabajo y el [checklist de laboratorio](documentacion/laboratorio.md) lista las comprobaciones físicas pendientes.
