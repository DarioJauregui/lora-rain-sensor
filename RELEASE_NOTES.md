# LoraRainSensor 1.3.0-prototype

Actualizar ambos nodos. Nuevo protocolo 5 y canal España/UE **869,525 MHz**, 10 dBm. Se conservan la clave LoRa y acceso Wi-Fi.

- Receptor para **GPIO5 → PN2222 → IN activo LOW**, contacto **COM-NC**. No usar el antiguo perfil de conexión directa LOW.
- Seguimiento directo habilitado: MOJADO energiza bobina y abre NC; SECO la desenergiza y cierra NC. **Rel ON = NC cerrado esperado**, sin realimentación física.
- Sin ARMAR ni restauración pendiente. Prueba local de dos segundos independiente de LoRa; pulso configurable opcional.
- Estados/ACK prioritarios, paquetes compactos, FIFO de cambios, aceptación de ACK tardío y resincronización rápida tras reinicio o pérdida de sesión. Sin reiniciar el ESP32 para recuperar cobertura.
- Historial de radio sin cupo de paquetes y administración con presupuesto separado; informes cada cinco segundos por defecto.
- CSV circular en ambos equipos, recuperación de almacenamiento mediante diálogo y resultados junto a cada control. HTTP 202 sigue pendiente hasta respuesta real.

Las dos imágenes son aplicaciones OTA para Heltec V3 y particiones de 8 MB. No son imágenes completas de flash. La primera actualización inicia el perfil Prototipo y el nuevo receptor en seguimiento; los ajustes posteriores persisten. No formatear LittleFS sin descargar primero los datos que se quieran conservar.

Pruebas automatizadas con adaptadores de radio, GPIO, NVS y filesystem; validación física de radio, flash, relé, OTA y consumo pendiente. Procedimiento en docs/VALIDATION.md.
