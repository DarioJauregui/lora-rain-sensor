#pragma once
#include <Arduino.h>
inline String pulseControls(){
  return F("<section id='receiverControls'><h2>Funcionamiento del receptor</h2>"
    "<p>GPIO5 → PN2222 → IN activo LOW · COM-NC. Rel ON = NC cerrado; sin realimentación.</p>"
    "<form action='/receiver' data-save data-pulse><div class='grid'>"
    "<label>Salida automática<select name='armed'><option value='1'>Habilitada</option><option value='0'>Deshabilitada</option></select></label>"
    "<label>Modo de salida<select name='follow'><option value='1'>Seguimiento directo de MOJADO/SECO</option><option value='0'>Pulso temporizado</option></select></label>"
    "<label>Política del pulso<select name='policy'><option value='0'>Un pulso por episodio</option><option value='1'>Prolongar mientras esté mojado</option><option value='2'>Repetir al terminar</option></select></label>"
    "<label>Al perder LoRa<select name='loss'><option value='0'>Conservar bobina</option><option value='1'>Energizar bobina (NC abierto)</option><option value='2'>Desenergizar bobina (NC cerrado)</option></select></label>"
    "<label>Detectar pérdida tras (s)<input name='loss_seconds' type='number' min='1' value='60' required></label>"
    "<fieldset class='duration'><legend>Duración del pulso</legend><div class='time-grid'>"
    "<label>Horas<input name='hours' type='text' inputmode='numeric' pattern='[0-9]+' value='0' required></label>"
    "<label>Minutos<input name='minutes' type='number' min='0' max='59' value='0' required></label>"
    "<label>Segundos<input name='seconds' type='number' min='0' max='59' value='1' required></label>"
    "<label>Milisegundos<input name='milliseconds' type='number' min='0' max='999' value='0' required></label></div></fieldset></div>"
    "<button type='button' class='info' data-help='Prototipo: seguimiento directo, habilitado y pérdida tras 60 s. MOJADO energiza bobina y abre NC. El pulso solo se utiliza en modo temporizado. Duración cero no produce pulso.' aria-label='Ayuda del receptor'>i</button>"
    "<p id='prodWarning' class='production-alert' hidden>Producción pendiente de validar: pérdida de enlace, suspensión, alimentación y tiempos.</p>"
    "<div class='actions'><button>Aplicar configuración</button><span id='receiverCommand' role='status'></span></div></form>"
    "<div class='actions' data-role='TX'><button data-command='/relay-test' data-value='on'>Prueba remota: energizar (2 s)</button><button data-command='/relay-test' data-value='off'>Prueba remota: desenergizar (2 s)</button></div></section>");
}
