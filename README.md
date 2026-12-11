# Token criptográfico ESP32 + Arduino Mega

El repositorio está en la Fase 3 de [plan.md](plan.md). El ESP32 integra la seguridad local, las tareas FreeRTOS y los enlaces seriales v1. El receptor v1 del Mega corresponde a la Fase 4 y el cliente Python a la Fase 5.

## Qué sketch corresponde a cada placa

| Placa | Sketch del firmware en desarrollo |
|---|---|
| ESP32-WROOM-DA | `firmware_esp32/firmware_esp32.ino` |
| Arduino Mega 2560 | `firmware_mega/firmware_mega.ino` |

En Arduino IDE se abre el `.ino` de la placa desde su carpeta completa. El `.ino` contiene `setup()` y `loop()`. Arduino compila también los `.cpp` del sketch y usa las declaraciones de los `.h` incluidos. El ESP32 separa criptografía, RTC y persistencia para probar su lógica en PC con sustitutos de hardware. El Mega mantiene en su `.ino` la recepción del prototipo y el control de LCD con Wire y `hd44780_I2Cexp`.

Para repetir el montaje de Fase 0, usar juntos `tests/diagnostics/esp32/totp_uart/totp_uart.ino` y `tests/diagnostics/mega/lcd_uart/lcd_uart.ino`. El ESP32 de Fase 3 emite tramas v1 por UART2. Para verificarlas en laboratorio antes de la Fase 4, observar TX17 con un receptor de 3,3 V.

| Carpeta | Contenido |
|---|---|
| `tests/diagnostics/esp32/totp_uart/`, `tests/diagnostics/mega/lcd_uart/` | Copias de los sketches previos al desarrollo integrado. |
| `tests/diagnostics/esp32/perifericos_esp32/`, `tests/diagnostics/mega/perifericos_mega/` | Sketches nuevos para comprobar las API de las bibliotecas mediante compilación. |
| `tests/` | Integridad de los respaldos, harness C++17 de la Fase 1 y comparación de fixtures con Python. |
| `cliente_python/` | Dependencias de ejecución y de desarrollo. El cliente de terminal corresponde a la Fase 5. |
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

[Checklist para la próxima visita al laboratorio](documentacion/laboratorio.md).
