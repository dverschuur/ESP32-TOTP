# AGENTS.md — Instrucciones para Codex y agentes de desarrollo

## 1. Regla de lectura y alcance

**Antes de implementar cualquier módulo, lee `plan.md` para respetar el esquema de datos y contratos definidos.**

`plan.md` es la fuente de verdad para arquitectura, GPIO, datos, seguridad, contratos seriales v1, fases y criterios de aceptación. Inspecciona primero el repositorio y los sketches existentes. Conserva los diagnósticos que funcionaron en laboratorio y no reemplaces archivos ajenos a la tarea. Si una decisión requiere cambiar pinmap, formato persistente, protocolo o comportamiento de seguridad, explica el cambio y actualiza el plan, ambos extremos y pruebas coordinadamente; no hagas cambios incompatibles en silencio.

Alcance aprobado: eliminar el buzzer y su etapa electrónica; GPIO33 queda libre. Usar únicamente alertas visuales LCD/RGB/MAX7219. Mantener el HSM educativo en el cliente Python de terminal (`status`/`auth`), sin GUI, aplicaciones adicionales ni integración HSM con servicios reales. La interoperabilidad externa se limita al modo TOTP.

## 2. Stack y convenciones

| Área | Stack |
|---|---|
| ESP32 | C++ con Arduino-ESP32, APIs nativas ESP-IDF, mbedTLS, Preferences/NVS, FreeRTOS, UART2, I2C `driver/i2c.h` compatible con core probado. |
| Mega | C++ con Arduino AVR, registros ATmega2560 TWI y SPI, UART1, LCD HD44780/PCF8574 y MAX7219. |
| PC | Python 3.10+; `pyserial`, `hmac`, `hashlib`, `secrets`, `base64`, `argparse`, `getpass`, `time`. No ejecutar Python en microcontroladores. |
| Paquetes | Arduino Boards Manager / `arduino-cli core` para cores; pip + `.venv` para Python, requisitos fijados en `cliente_python/requirements.txt` y `requirements-dev.txt`. |
| Pruebas | pytest, harness C++ nativo con g++ (C++17, HAL falsos), Arduino CLI para compilación cruzada; Wokwi opcional. |

- Arduino IDE para montaje, Arduino CLI para verificación reproducible. No introducir Wire.h, RTClib, PlatformIO u otras librerías/frameworks por comodidad sin justificación y actualización acordada. RTClib está instalada pero no se usa en la arquitectura objetivo.
- Versionar/registrar versiones reales de Arduino CLI, cores Arduino-ESP32 y Arduino AVR, Python, dependencias y toolchain nativo en `documentacion/entorno.md`. No asumir que las versiones actuales son las probadas. Usar `arduino-cli core list` y `arduino-cli board listall` para confirmar.
- C++: tipos/enum/clases `PascalCase`, funciones y variables `snake_case` para nuevos módulos (se permite conservar nombres existentes como `generateTOTP` y `initI2C` al extraer código validado); constantes y enumeradores `UPPER_SNAKE_CASE`. Archivos `snake_case.h/.cpp`, `#pragma once` o include guards. `setup()` y `loop()` según Arduino. Enteros de ancho explícito (`uint8_t`, `uint32_t`, `uint64_t`), buffers con tamaño acotado, sin VLA ni asignaciones dinámicas innecesarias en AVR. Evitar `String` en rutas de parser críticas. Comentarios y documentación en español, identificadores técnicos en inglés, UTF-8.
- Python: PEP 8, `snake_case`, `PascalCase` para clases, constantes en mayúsculas, type hints en interfaces y módulos importables. Usar `python -m cliente_python...`; `COM12` es configurable, no una constante universal. No secretos en argumentos, logs ni fixtures.
- Tiempos con unidades en nombres (`_ms`, `_s`), Unix UTC de 64 bits para RTC/TOTP y reloj monotónico para timeouts/penalizaciones; manejo de rollover. ASCII/LF y tamaños exactos en protocolo. No imprimir TOTP por USB en modo operativo. No habilitar Wi-Fi/Bluetooth.
- Separar lógica del dominio de HAL Arduino para probar código C++ real en host; `TaskState` es único dueño de estado/NVS. Invalidar resultados obsoletos mediante generación. No bloquear tareas de entradas ni UART; usar colas y timeouts. Todo comando sensible debe pasar por máquina de estados, jamás por un atajo del parser.
- Aprovisionamiento TOTP: implementar `--totp-source generate|import` conforme a `plan.md` §4.3. Generar 20 bytes con `secrets` y guardar Base32 en fichero privado para Google Authenticator, o solicitar por `getpass` una semilla Base32 existente, validar y decodificar exactamente 20 bytes. No truncar ni rellenar claves; si no es compatible, rechazar antes de transmitir. Mantener NVS de 108 bytes, PROVISION v1 y clave HMAC independiente. No habilitar reaprovisionamiento remoto. Probar ambos modos con fixtures públicas; las pruebas manuales de GitHub deben usar cuenta de prueba autorizada, sin credenciales ni semillas en Git, Drive, logs o capturas.
- Usar claves públicas RFC solo en fixtures/diagnósticos, claves de demostración independientes por función aprovisionadas en NVS, sin secretos versionados. No activar eFuses irreversibles, borrar Flash, provisionar placas ni cargar firmware sin autorización. No conectar señales de 5 V al ESP32.

## 3. Comandos de verificación (desde raíz, PowerShell)

### 3.1 Preparación del entorno (una vez)

Requiere Arduino CLI y Python 3.10+, y g++ con soporte C++17 (p. ej. toolchain MinGW-w64 en Windows, disponible en PATH). Si los cores no están instalados, instalar las versiones registradas por el equipo. No actualizar automáticamente un core que funcionó.

```powershell
arduino-cli version
arduino-cli core list
arduino-cli board listall "ESP32-WROOM-DA Module"
arduino-cli board listall "Arduino Mega"
python --version
g++ --version
python -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r cliente_python/requirements.txt -r cliente_python/requirements-dev.txt
```

En fase 0 crear los dos archivos de requisitos (runtime `pyserial`, desarrollo `pytest`, con versiones fijadas tras verificar compatibilidad). Registrar las versiones de cores; si no existen aún, configurar el índice oficial de Espressif (https://espressif.github.io/arduino-esp32/package_esp32_index.json) y los cores `esp32:esp32` y `arduino:avr` mediante Arduino CLI/IDE, fijando versión elegida. Confirmar FQBN local. No usar instalación o acceso a red sin permiso cuando el entorno lo requiera.

### 3.2 Comprobaciones obligatorias antes de declarar un cambio terminado

```powershell
arduino-cli compile --fqbn esp32:esp32:esp32da firmware_esp32
arduino-cli compile --fqbn arduino:avr:mega:cpu=atmega2560 firmware_mega
.\.venv\Scripts\python.exe -m pytest -q
```

ESP32-WROOM-DA fue la selección del laboratorio; FQBN `esp32da` corresponde a esa placa en boards.txt de Arduino-ESP32 3.3.0. Confirmar versión/placa real antes de cambiar opciones. Mega debe compilar para ATmega2560. Estos comandos compilan sin subir firmware, sin puerto COM ni hardware conectado. En otros sistemas usar `.venv/bin/python` en lugar de la ruta de Windows.

Crear `tests/test_firmware_native.py` en fase 1/2 para compilar y ejecutar harness C++ usando `g++ -std=c++17` contra los módulos portables reales y HAL falsos. El test debe fallar claramente si falta compilador o si falla compilación/ejecución; no omitir silenciosamente pruebas obligatorias. Verificar al menos máquina de estados, serialización del registro, parser ESP32, parser Mega, máscaras de matriz y fallos. Si mbedTLS/crypto depende del target, probar fixtures contra backend nativo compatible donde sea viable, y comprobar implementación real con diagnóstico físico. `tests/test_crypto.py` incluye referencia RFC y cross-language; una referencia Python sola no valida el firmware.

### 3.3 Comando unificado objetivo

Crear en fase 0 `scripts/verify.ps1` que ejecute los tres comandos de 3.2, compruebe `$LASTEXITCODE` después de cada comando externo, y finalice con código distinto de cero ante cualquier fallo. No instalar dependencias, cargar firmware, borrar NVS ni modificar pines desde este script. Ejecutarlo desde la raíz:

```powershell
powershell -NoProfile -File scripts/verify.ps1
```

Durante desarrollo por fases, ejecutar todas las verificaciones disponibles, incluidas las de módulos afectados; registrar explícitamente las que aún no existen o están bloqueadas por herramientas. Antes de la entrega final las tres deben pasar. No declarar `pytest` exitoso si no recolecta pruebas (exit code 5). No inventar salidas de comandos ni confundir compilación con prueba física.

## 4. Flujo de trabajo del agente

1. Leer plan y AGENTS; revisar archivos y estado Git sin destruir cambios del usuario.
2. Identificar fase y criterios de aceptación aplicables. Implementar cambios mínimos, añadir pruebas positivas, negativas y de bordes (timeout, rollover, trama parcial, registro inválido, cancelación, reinicio).
3. Ejecutar verificaciones de sección 3. Corregir fallos propios, sin relajar pruebas para ocultar regresiones. Mantener protocolo consistente entre ESP32, Mega y Python.
4. Actualizar checklist del plan únicamente con evidencia; explicar archivos cambiados, comandos/resultados reales, blockers, supuestos y pruebas físicas pendientes.

Para montaje físico usar checklist de fase 7 en `plan.md`; ninguna prueba en host garantiza contraste, corriente disponible, niveles lógicos, orientación de matriz, batería RTC ni funcionamiento con las placas finales. Mantener secretos fuera de Git y Drive; confirmar autorización docente antes de cambios de alcance o acciones irreversibles.
