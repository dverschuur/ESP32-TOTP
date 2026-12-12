# Guía para la sesión de montaje

La Fase 6 dejó **64 pruebas locales aprobadas, ocho compilaciones exitosas y un ZIP de laboratorio verificado**. El montaje de las placas finales y su aceptación física corresponden a la Fase 7. Las comprobaciones de esta guía se marcan durante la sesión. [Resultados locales](entorno.md#fase-6) · [Checklist de laboratorio](laboratorio.md).

## Qué se hizo en cada fase

| Fase | Resultado |
|---|---|
| **0 · Preparación** | Se congelaron el pinmap y los contratos v1, se fijó el entorno de compilación y se conservaron los sketches de diagnóstico y las capturas disponibles del laboratorio previo. |
| **1 · Crypto, RTC y persistencia** | Se implementaron TOTP, HMAC y PBKDF2, el acceso al DS3231 y el registro NVS v1 de 108 bytes. Las pruebas de host cubrieron vectores de referencia, corrupción del registro y fallos del RTC. |
| **2 · Seguridad local** | Se integraron encoder, pulsadores y RGB con PIN, penalización persistente, bloqueo por inactividad, CONFIG y confirmación física nueva. |
| **3 · ESP32 y protocolo v1** | Se integraron tareas FreeRTOS en ambos núcleos, recepción de comandos por UART0, caducidad de solicitudes y publicación de vistas por UART2. Se compiló el diagnóstico separado de núcleos. |
| **4 · Mega e interfaz** | Se integraron el receptor UART1 v1, el LCD I²C y el MAX7219 por SPI. Se verificaron con HAL falsas las vistas, el plazo de retirada del código y la recuperación del LCD. |
| **5 · Cliente Python** | Se implementaron `status`, `auth`, `provision` con `generate` e `import`, y `sync_rtc`. Se verificaron con transporte simulado los plazos, el MAC, el respaldo privado y la compatibilidad con C++. |
| **6 · Verificación y preparación** | Se recompilaron los dos firmwares y los diagnósticos, se ampliaron las pruebas negativas y se prepararon esquemas, materiales, cronograma, informe preliminar y ZIP con sumas SHA-256. |
| **7 · Montaje físico** | Pendiente. Esta sesión debe aportar los resultados de las placas, periféricos y flujos completos. |
| **8 · Informe y entrega** | Pendiente. Incorporar la evidencia real del montaje al informe final y preparar la entrega. |

## Paso 1 · Preparar la PC, las placas y el material

1. Lleva `build/fase6/laboratorio-20261212-180343700.zip`, extrae el contenido y coteja `SHA256SUMS.txt`. Ubica `fuentes/firmware_esp32/` y `fuentes/firmware_mega/` para el montaje operativo. Reserva los respaldos y el diagnóstico de núcleos para sus ensayos.
2. Identifica las unidades autorizadas, anota modelo y revisión, y confirma los cables USB de datos, el multímetro, la fuente de la matriz, el buffer UART y la batería apropiada para el módulo DS3231. Anota las versiones del IDE, los cores y las bibliotecas efectivamente instaladas. Revisa la [lista de materiales](preparacion_laboratorio.md#materiales-y-herramientas) y el [entorno verificado](entorno.md#placas-y-bibliotecas-instaladas).
3. Desde la raíz del repositorio o `fuentes/` del ZIP, prepara Python si hace falta. Selecciona en la PC el puerto del **ESP32** y cierra el monitor serie antes de ejecutar el cliente. Cambia `COM12` por el puerto detectado.

```powershell
python -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r cliente_python/requirements.txt
$tokenPort = 'COM12'
$tokenDirectory = Join-Path $env:LOCALAPPDATA 'TokenArquitectura'
New-Item -ItemType Directory -Path $tokenDirectory -Force | Out-Null
$tokenBackup = Join-Path $tokenDirectory 'laboratorio.private.json'
```

**Registra** las unidades, los puertos y las versiones. Para diagnosticar una discrepancia, primero compara las versiones del laboratorio con las registradas, antes de actualizar paquetes.

## Paso 2 · Montar y medir el circuito básico

1. Con las fuentes desconectadas, prepara tierra común y rieles positivos separados. Comprueba continuidad, polaridad y tensión de cada riel antes de instalar sus módulos. Mantén toda señal de 5 V fuera de los GPIO del ESP32.
2. Monta primero el **DS3231** en el ESP32 con SDA GPIO21, SCL GPIO22 y 3,3 V. Comprueba los pull-ups y la compatibilidad de la batería con el circuito del módulo. Monta el **LCD1602** en el Mega con SDA D20, SCL D21 y 5 V. Revisa su contraste.
3. Monta el enlace unidireccional **ESP32 TX2 GPIO17 → Mega RX1 D19**, 9600 8N1. Usa la adaptación de niveles prevista y deja D18/TX1 del Mega sin cable. La conexión directa requiere comprobar el margen lógico en las unidades finales.
4. Añade el encoder con GPIO25, GPIO26 y GPIO32, confirmar en GPIO13 y cancelar en GPIO14. Monta el RGB en GPIO16, GPIO19 y GPIO23 con su resistencia por canal, según la polaridad del LED. Añade la matriz a D51, D52 y D53 con su fuente de 5 V validada e intensidad inicial mínima. Si la fuente de la matriz queda pendiente, completa primero el flujo con LCD y RGB.

**Registra** las tensiones de los rieles, el tipo de RGB, la referencia de la fuente, la orientación del módulo y la ruta UART elegida. Para el patillaje y las redes de alimentación, sigue el [diagrama de conexiones](diagramas/conexiones.md) y el [esquema eléctrico](diagramas/esquema_electrico.md).

## Paso 3 · Cargar los firmwares y comprobar el arranque

1. En las unidades autorizadas, abre cada sketch operativo desde su carpeta completa. En Arduino IDE selecciona **ESP32-WROOM-DA Module** para `firmware_esp32.ino` y **Arduino Mega or Mega 2560 / ATmega2560** para `firmware_mega.ino`. Comprueba el puerto de cada placa antes de cargar.
2. Arranca las dos placas. El LCD debe pasar de espera al estado que envíe el ESP32. Una unidad inicial debe mostrar `UNPROVISIONED` en `status` y una unidad ya configurada debe arrancar bloqueada o penalizada. El TOTP debe quedar oculto. Con el monitor serie cerrado, consulta el estado con el cliente.

```powershell
.\.venv\Scripts\python.exe -m cliente_python.client --port $tokenPort status
```

3. Comprueba que abrir y cerrar el cliente conserva el estado del token. Si el USB reinicia la placa, registra ese comportamiento antes de aprovisionar. Para aislar el enlace, observa TX17 con un receptor de 3,3 V y masa común, solo en recepción. En una vista estable debe verse el heartbeat de aproximadamente 1 s.

**Registra** estado inicial, validez del RTC, dirección o detección del LCD y llegada de tramas al Mega. Si se autoriza un ensayo separado, comprueba `PASS HMAC`, `PASS TOTP` y `PASS PBKDF2` con el diagnóstico mbedTLS, y `# CORE0 mask=6 CORE1 mask=25` con el de núcleos. Vuelve al firmware operativo antes de la prueba integrada. [Ensayos de diagnóstico](laboratorio.md#comprobaciones-físicas-de-fase-1).

## Paso 4 · Aprovisionar, sincronizar y comprobar PIN

1. En una unidad de prueba con NVS vacía, mantén **confirmar y cancelar desde el arranque durante 3 s**. Suelta ambos cuando entre en CONFIG. Comprueba `CONFIG` con `status`. Elige un nombre de respaldo nuevo fuera de Git y Drive.
2. Ejecuta el aprovisionamiento generado. Escribe el PIN de prueba sin eco. Cuando el cliente indique que el archivo privado se guardó y pida confirmación, pulsa confirmar de nuevo. Espera el OK y el retorno a `LOCKED`.

```powershell
.\.venv\Scripts\python.exe -m cliente_python.provision --port $tokenPort --output $tokenBackup --totp-source generate
```

Si se pierde la respuesta, conserva el respaldo y consulta `status` antes de decidir si se repite. Una unidad con registro existente debe conservarlo ante un nuevo `PROVISION`.

3. Pulsa el encoder desde la vista bloqueada, gira para seleccionar cada dígito y pulsa para introducirlo. Con la sesión abierta, **mantén confirmar y añade cancelar durante 3 s** para entrar en CONFIG autenticado. Con la PC en hora, ejecuta el ajuste y da una confirmación nueva cuando se solicite.

```powershell
.\.venv\Scripts\python.exe -m cliente_python.sync_rtc --port $tokenPort
```

4. Comprueba que `status` muestre «RTC válido» y mide la diferencia RTC–PC en UTC con una lectura de diagnóstico autorizada o captura del RTC con referencia de tiempo. El objetivo es **≤2 s**. El OK de `TIME` indica que el firmware verificó la lectura, y la diferencia respecto a la PC se anota como medición aparte. Sal de CONFIG y desbloquea de nuevo.
5. Más adelante, prueba tres PIN erróneos, el primer bloqueo de **30 s**, el reinicio durante la penalización y el escalado **60/120/240/300 s**. Comprueba que el PIN correcto restablece la penalización cuando el token vuelve a permitir intentos. Verifica el cierre después de **60 s** sin actividad física. Si el tiempo de laboratorio es corto, realiza primero el flujo positivo de los pasos 5 y 6.

**Registra** el retorno a bloqueado, la diferencia UTC, la respuesta a los giros y pulsaciones, el intervalo de bloqueo antes y después del reinicio y el resultado del PIN correcto.

## Paso 5 · Verificar TOTP y vistas

1. Con sesión abierta y RTC válido, introduce manualmente `totp_base32` del respaldo de prueba en Google Authenticator. Compara el LCD y la aplicación durante **tres intervalos consecutivos**. Comprueba los cambios cada 30 s y la barra de **8/4/1 columnas** a **30/15/3 s**. Verifica también reloj de arena, marca, X, RGB y contraste.
2. Comprueba que el código desaparezca al bloquear o cancelar. Desbloquea de nuevo y deja para después de HMAC los ensayos que interrumpen la alimentación o los buses.

**Registra** coincidencia por intervalo, presentación del LCD, orientación de la matriz y resultado del bloqueo.

## Paso 6 · Verificar HMAC con confirmación física

1. Con la sesión desbloqueada y en la vista normal, ejecuta el reto. Comprueba que el cliente queda esperando, pulsa confirmar de nuevo y observa la indicación de MAC verificado.

```powershell
.\.venv\Scripts\python.exe -m cliente_python.client --port $tokenPort auth --key-file $tokenBackup
```

2. Repite bloqueado, penalizado, cancelado, sin pulsar y con un archivo que contenga una clave de prueba incorrecta. Revisa que cada caso termine en rechazo. El firmware vence el reto a los **15 s** y el cliente usa un plazo de **20 s**.
3. Mantén confirmar antes de iniciar otro reto y comprueba que el cliente sigue esperando. Suelta y pulsa de nuevo dentro del plazo para autorizar el reto. Con material sintético, completa las comprobaciones de id, respuestas tardías, MAC anterior, duplicados y tramas inválidas del [checklist de protocolo](laboratorio.md#comprobaciones-físicas-de-fase-3).

**Registra** un caso positivo y los negativos con el resultado del cliente y su código de salida. Mantén fuera de las evidencias las claves, semillas y datos de recuperación.

## Paso 7 · Probar fallos, reinicios y autonomía

1. Comprueba que el código desaparezca con RTC inválido. Interrumpe el tráfico con un útil de desconexión UART preparado y aprobado. El código debe desaparecer y la matriz apagarse al vencer el código o tras **3 s sin trama válida**, lo que ocurra primero. Comprueba que las tramas inválidas no prolonguen el plazo y que el Mega arranque sin mostrar un código anterior.
2. Prueba el LCD ausente al arrancar, su recuperación y qué texto queda visible durante un fallo real de I²C con un montaje de prueba aprobado. Una pantalla sin comunicación puede retener lo último que mostraba. Prepara con las fuentes desconectadas los puntos donde se simulará una interrupción.
3. Comprueba que el DS3231 mantiene la referencia durante **60 s sin alimentación principal**, con su batería compatible. Restablece el montaje de forma segura. Con las dos placas alimentadas por USB independiente y sin enlace de datos a la PC, desbloquea y verifica que el TOTP siga funcionando. Mide tensión, corriente y temperatura de la fuente con la matriz y observa **al menos 5 min** de operación continua.

**Registra** los tiempos de retirada, la recuperación del LCD, el resultado del reinicio del Mega, la retención del reloj, la autonomía y las medidas de alimentación.

## Paso 8 · Ensayo de importación y cierre

1. Si dispones de una **cuenta de prueba autorizada de GitHub** y de otra unidad inicial autorizada o un procedimiento de reinicialización local autorizado, comprueba primero que el perfil externo es SHA1, seis dígitos y 30 s, y que la semilla Base32 se decodifica a **20 bytes**. Actualiza `$tokenPort` con el puerto de esa unidad, entra en CONFIG con el gesto del paso 4 y usa un respaldo nuevo. Si el perfil o la longitud son incompatibles, registra el impedimento y conserva el resultado del modo generado.

```powershell
$tokenImportBackup = Join-Path $tokenDirectory 'laboratorio-importado.private.json'
.\.venv\Scripts\python.exe -m cliente_python.provision --port $tokenPort --output $tokenImportBackup --totp-source import
```

2. En la unidad importada, repite la sincronización, desbloquea y valida manualmente ante GitHub el TOTP del LCD. Conserva los mecanismos de recuperación de la cuenta de prueba según el procedimiento autorizado.
3. Completa el [checklist](laboratorio.md) con fecha, placas, versión de compilación, resultado y evidencia. Usa estados **Pasó**, **Falló** o **Pendiente**. Si el resultado depende de una fuente, un módulo o una cuenta que faltó, documenta el motivo.

| Prueba | Resultado | Medición o evidencia | Observación |
|---|---|---|---|
| RTC–PC después de sincronizar | | Diferencia en s | |
| Coincidencia TOTP en tres intervalos | | Cantidad de intervalos coincidentes | |
| HMAC confirmado, cancelado y vencido | | Resultado y código de salida | |
| UART sin trama válida | | Tiempo hasta retirar el código | |
| Pérdida de I²C y recuperación | | Vista visible y tiempo de recuperación | |
| Penalización tras reinicio | | Tiempo del bloqueo | |
| Matriz y fuente bajo carga | | V, mA, temperatura y brillo | |
| Autonomía y operación continua | | Duración y reinicios observados | |
| Importación autorizada | | Resultado o incompatibilidad | |
