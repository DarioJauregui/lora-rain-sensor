# LoraRainSensor 1.3.0-prototype

Prototipo para dos **Heltec WiFi LoRa 32 V3**. Emisor con lluvia física/manual y receptor con seguimiento directo y pulso opcional. **Actualizar ambos equipos**: protocolo 5, canal UE **869,525 MHz**, BW125, SF7, 10 dBm.

## Instalar y empezar

Descargas OTA de [v1.3.0-prototype](https://github.com/DarioJauregui/lora-rain-sensor/releases/tag/v1.3.0-prototype):

- [LoraRainSensor-Emisor.bin](https://github.com/DarioJauregui/lora-rain-sensor/releases/download/v1.3.0-prototype/LoraRainSensor-Emisor.bin)
- [LoraRainSensor-Receptor.bin](https://github.com/DarioJauregui/lora-rain-sensor/releases/download/v1.3.0-prototype/LoraRainSensor-Receptor.bin)
- [SHA256SUMS.txt](https://github.com/DarioJauregui/lora-rain-sensor/releases/download/v1.3.0-prototype/SHA256SUMS.txt)

Son aplicaciones OTA, no imágenes completas de flash. Subir el archivo de cada rol desde su portal Wi-Fi, en Configuración → Actualizar firmware. Conservar la tabla de particiones Heltec de 8 MB y no borrar toda la flash durante una actualización normal. OTA conserva acceso Wi-Fi, clave LoRa, ajustes del sensor y archivos.

1. Conectar antenas y alimentar ambas placas.
2. Conectar al Wi-Fi de cada placa y abrir `http://192.168.4.1`. Usuario `admin`; contraseña individual mostrada en OLED durante los primeros 30 segundos. No hay contraseñas adicionales para configurar relé, sensor o memoria.
3. La clave LoRa existente se conserva. Solo para un par nuevo: guardar una misma clave privada de 64 caracteres hexadecimales en ambos, desde Configuración → Emparejamiento. Su huella permite comprobar que coinciden sin exponerla. Tras borrar toda la flash, usar una clave nueva.
4. Este cambio de arquitectura inicia una vez el perfil Prototipo, emisor con informes cada 5 s y receptor en seguimiento directo habilitado. Los cambios posteriores persisten al reiniciar. No utiliza los antiguos valores de pin, inversión, armado ni restauración de activaciones del receptor.
5. En Emisor, pulsar **MOJADO** o **SECO** directamente. Se selecciona modo manual y se envía por LoRa; no depende de AO/DO. **Sensor físico** recupera AO. El origen manual y su valor se conservan al reiniciar en Prototipo; Producción utiliza el sensor físico.

## Hardware confirmado y significado de los estados

| Equipo | Conexión |
|---|---|
| TX | AO GPIO4; DO GPIO2 opcional; sensor a 3,3 V |
| RX | GPIO5 → resistencia → base PN2222; emisor a GND común; colector a IN del módulo de 5 V |
| Módulo RX | Disparo IN activo LOW; contacto utilizado COM-NC |

El transistor invierte el control. El firmware usa el perfil fijo confirmado, sin opciones de GPIO2 o inversión directa que puedan contradecirlo.

| Entrada en seguimiento | GPIO5 | Bobina | COM-NC esperado | Interfaz |
|---|---|---|---|---|
| Sin estado válido tras arrancar | LOW | Desenergizada | Cerrado | Rel ON |
| MOJADO | HIGH | Energizada | Abierto | Rel OFF |
| SECO | LOW | Desenergizada | Cerrado | Rel ON |

**Rel ON significa continuidad esperada entre COM y NC**. Se muestran por separado GPIO y bobina. No hay realimentación física del contacto.

La prueba local de energizar/desenergizar dura dos segundos y funciona sin LoRa. Después vuelve al estado automático vigente; si nunca recibió un estado válido, vuelve a bobina desenergizada. También puede solicitarse desde TX al seleccionar Receptor y esperar confirmación LoRa.

## Usar el portal

Selector TX/RX fijo, fondo azul/naranja por equipo y monitor lateral de enlace en ordenador; en móvil aparece antes de los controles. Cada vista muestra su dispositivo. Cambiar de vista no cambia de Wi-Fi: **Wi-Fi directo** identifica al anfitrión y **Vía LoRa** al remoto. OTA y almacenamiento se gestionan conectándose directamente a su placa.

Cada acción muestra su resultado junto al control. **Pendiente** no equivale a aplicada: un HTTP 202 solo admite una solicitud. El modo manual local se refleja inmediatamente y espera ACK del estado; los cambios remotos esperan respuesta LoRa. Los errores no se presentan como éxito. Los ajustes avanzados están en Configuración; ayudas `i` funcionan al tocar. Los desplegables no se cierran con el refresco.

En **Prototipo**, ambos equipos permanecen despiertos. El sensor se lee cada 50 ms y los estados de enlace se informan cada 5 s por defecto; un cambio genera un envío inmediato, sujeto al tiempo de radio disponible. Pueden apagarse Wi-Fi y pantalla; reiniciar reabre Wi-Fi. El botón ↻ pide otro intercambio real, sin rejuvenecer mediciones antiguas.

En **Producción**, aparece una advertencia roja. TX puede confirmar lecturas y dormir entre ellas; requiere validar consumo, DO, intervalos y política de pérdida de enlace. Este modo no añade armado o confirmaciones escritas a las pruebas del prototipo.

### Salida y sensor

Seguimiento directo por defecto: mientras esté MOJADO energiza bobina; SECO la desenergiza. En modo Pulso se eligen duración H:M:S:ms y política: uno por episodio, prolongar mientras esté mojado o repetir al terminar. Duración cero no produce pulso; el entero de 64 bits admite tiempos largos sin límite artificial de horas. No se guarda una activación en curso ni se exige rearme después de reiniciar.

Al perder enlace: conservar bobina, energizarla o desenergizarla. Valor inicial: conservar, tras 60 s sin estado válido. Al recuperarse se aplica el estado actual. Deshabilitar la salida automática desenergiza bobina y se indica expresamente; volver a habilitar no requiere escribir códigos.

Calibración AO 0–4095: mojado si AO ≤ umbral de entrada y seco si AO ≥ umbral de salida. La histéresis evita oscilaciones. AO no es intensidad de precipitación. Un sensor desconectado no puede diagnosticarse de forma fiable por esos umbrales, pero no condiciona las órdenes manuales.

## Registro y diagnóstico

Ambos equipos tienen dos segmentos circulares de **16 KiB** en LittleFS. Configuración → Registro permite descargar `/logs.csv` e inicializar memoria con una confirmación visual, sin frases escritas. Inicializar borra los archivos de LittleFS y conserva NVS. No se formatea automáticamente al fallar un montaje.

El CSV incluye UTC en milisegundos cuando el navegador ha sincronizado la hora y tiempo monotónico de arranque siempre, rol, evento y valor. Se registran arranques, cambios de sensor y modo, órdenes, ACK, salida, errores, pérdida y recuperación. Los archivos sobreviven a reinicios; el evento de arranque identifica el nuevo periodo monotónico. No contienen credenciales.

Se muestra el error real de montaje/escritura/formato. Si falta la partición `spiffs`, OTA de aplicación no puede crearla: hace falta restaurar la tabla correcta por USB. El fallo del registro no deshabilita el relé ni el enlace. El reloj UTC de registros es independiente del reloj usado para limitar radio.

TX conserva además la grabación de experimento: Grabar, Detener y Descargar CSV. Una muestra por segundo más eventos, un archivo hasta 1 MiB, nombre con UTC inicial y duración. Continúa aunque se desconecte el móvil; descargar lo cierra. Antes de reemplazarlo se ofrece descargar la anterior. Al reiniciar se conserva el archivo, sin continuar automáticamente la sesión.

Diagnóstico distingue tiempo desde el ACK, espera por presupuesto, errores de lectura/CRC, formato/versión, autenticación, reinicio del par y recuperación del SX1262. RSSI/SNR y calidad son orientativos, no una medición de distancia. No se reinicia el ESP32 para intentar recuperar cobertura.

## Radio y comprobación

Perfil autorizado para estas pruebas en España/UE: **869,525 MHz**, BW125, SF7, CR4/5, 10 dBm. Presupuesto conservador de **300 s por ventana móvil de al menos una hora**, inferior al ciclo del 10 % admitido en 869,4–869,65 MHz; administración limitada además a 60 s dentro del total. Se contabiliza cada intento con el tiempo calculado por RadioLib y margen. Ver [Decisión UE 2025/105, banda 54](https://www.boe.es/buscar/doc.php?id=DOUE-L-2025-80100). Esta configuración no constituye una certificación del equipo.

Paquetes compactos con HMAC, sin rebajar la autenticación existente; las credenciales de administración siguen cifradas. Estados y ACK tienen prioridad frente a administración. El historial no tiene un cupo de paquetes que se agote artificialmente. Tras un reinicio o pérdida de sesión se negocia de nuevo automáticamente, conservando los estados pendientes. Las selecciones aceptadas se entregan en orden en una cola de 16 más la trama en vuelo; una cola llena se informa y rechaza nuevas órdenes manuales. En una saturación física se registra el desbordamiento y se conserva el estado más reciente.

Dependencias fijadas: Arduino-ESP32 3.3.2, RadioLib 7.8.1 y U8g2 2.36.17. `libraries/RainLink` es la biblioteca local. GitHub Actions ejecuta pruebas y compila los dos sketches antes de publicar desde main. En Windows no se necesitan ejecutables nuevos de pruebas: `node tests/portal_test.mjs` funciona localmente; las pruebas C++ se ejecutan en Linux CI.

[Prueba física breve y alcance de las pruebas automáticas](docs/VALIDATION.md) · [Protocolo](docs/PROTOCOL.md) · [Cambios](CHANGELOG.md).

Licencias concretas de firmware, hardware y documentación pendientes; por ahora no se concede una licencia general de uso.
