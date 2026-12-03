# Historial

## 1.3.0-prototype

- Reconstrucción para GPIO5 → PN2222, IN LOW y COM-NC; seguimiento directo habilitado, pulso opcional y prueba local sin armado. Rel ON pasa a significar NC cerrado esperado.
- Protocolo 5 compacto: ACK tardíos, FIFO de estados, RESYNC tras reinicio y recuperación sin resets continuos.
- Perfil España/UE autorizado: 869,525 MHz, 10 dBm e informes de 5 s. Presupuestos independientes total/administración sin cupo de paquetes.
- Registros pequeños circulares en ambas placas, inicialización visual y errores de almacenamiento explícitos.
- Resultados junto a controles, confirmación real LoRa y configuración persistente.
- Pruebas de funciones reales TX/RX, dos horas virtuales, GPIO/NC, paquetes autenticados y CSV.


## 1.2.4-prototype

- Enlace LoRa con estados prioritarios, ACK/desafíos RX diferidos y reintentos/sesiones recuperados con mayor rapidez.
- Administración LoRa limitada a 6 s/h de un presupuesto total de 30 s/h; comunicaciones cifradas y autenticación conservadas.
- Receptor único con GPIO, disparo LOW/HIGH y contacto NO/NC configurables; perfil Prototipo siempre despierto.
- Pruebas de GPIO y límite reservado de emisión; protocolo 4.


## 1.2.3-prototype

- Vista modular de escritorio, estado del enlace lateral fijo, configuración desplazada a diálogo sin retirar funciones móviles.
- Identificación de par enlazado, diagnóstico de radio y recuperación de operaciones administrativas sin confirmación.
- Prueba local GPIO del relé limitada a 2 segundos, desarmada y con confirmación explícita; variantes GPIO2 activas HIGH/LOW.
- Registro circular por placa de eventos significativos con descarga y timestamp UTC cuando esté sincronizado.
- Clarificación del cableado NO/NC frente a la polaridad eléctrica y terminología Rel ON/OFF.


## 1.2.2-prototype

- Integración del firmware y documentación actual en main.
- Vistas separadas TX/RX, fondos por dispositivo, selector fijo y ayudas táctiles; telemetría sin cierres en cada refresco.
- Control manual con revisión por orden, repetición de estados y ACK ligado al estado enviado; retorno inmediato a lectura física. Las respuestas de administración devuelven el modo aplicado y distinguen aplicación de recepción del estado. Un estado HTTP antiguo no puede sobrescribir otro más reciente.
- Eventos específicos de modo y órdenes en el CSV existente; sin cambiar sus columnas.
- OLED con AO alineado, antigüedad de ACK, activación lógica y tiempos de estado; temporizador RX o `Temp --`.
- Receptor GPIO5, imágenes NO y NC. Pruebas de regresión y publicación desde main sin sobrescribir versiones existentes.
- Eliminados ejemplos de claves embebidas y generador de claves CI, obsoletos desde el emparejamiento en ejecución.

## 1.2.1-prototype

Selector Emisor/Receptor, telemetría agrupada, primeras órdenes manuales remotas y variante experimental RX GPIO2-NO. No utilizar esa variante con el mando cableado a GPIO5.

## 1.2.0-prototype

Emparejamiento en ejecución sin secretos en binarios públicos, administración LoRa cifrada, credenciales configurables, recuperación de acceso, contactos NO/NC y mejoras de interfaz.
