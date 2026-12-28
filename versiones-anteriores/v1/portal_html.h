// Pagina web del portal de configuracion (servida por el ESP32 en modo AP).
// Se guarda en PROGMEM para no gastar RAM.
#pragma once

static const char CONFIG_HTML[] PROGMEM = R"HTML(
<!DOCTYPE html><html lang="es"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Asistente de Voz</title>
<style>
:root{--bg:#0f172a;--card:#1e293b;--ac:#38bdf8;--tx:#e2e8f0;--mut:#94a3b8;}
*{box-sizing:border-box}
body{margin:0;font-family:system-ui,Segoe UI,Roboto,sans-serif;background:var(--bg);color:var(--tx);padding:16px}
.card{max-width:460px;margin:0 auto;background:var(--card);border-radius:16px;padding:20px;box-shadow:0 10px 30px rgba(0,0,0,.4)}
h1{font-size:20px;margin:0 0 4px}
p.sub{color:var(--mut);margin:0 0 18px;font-size:13px}
h2{font-size:13px;color:var(--ac);margin:18px 0 8px;text-transform:uppercase;letter-spacing:.5px}
label{display:block;font-size:13px;margin:10px 0 4px;color:var(--mut)}
input[type=text],input[type=password]{width:100%;padding:10px 12px;border-radius:10px;border:1px solid #334155;background:#0b1220;color:var(--tx);font-size:15px}
.row{display:flex;align-items:center;gap:8px;margin-top:12px}
.row input[type=checkbox]{width:18px;height:18px}
button{width:100%;margin-top:18px;padding:12px;border:0;border-radius:10px;background:var(--ac);color:#082f49;font-weight:700;font-size:15px;cursor:pointer}
.btn2{background:#334155;color:var(--tx);margin-top:8px}
#nets{list-style:none;padding:0;margin:8px 0 0;max-height:180px;overflow:auto}
#nets li{padding:10px;border:1px solid #334155;border-radius:8px;margin-bottom:6px;cursor:pointer;display:flex;justify-content:space-between;gap:8px}
#nets li:hover{border-color:var(--ac)}
#nets li.sel{border-color:var(--ac);background:#0b1220}
.msg{margin-top:14px;padding:10px;border-radius:8px;font-size:14px;display:none;line-height:1.45}
.warn{background:#7f1d1d;padding:10px;border-radius:8px;font-size:13px;margin-bottom:14px;line-height:1.45}
small{color:var(--mut)}
.eye{display:flex;align-items:center;gap:6px;margin-top:6px;font-size:12px;color:var(--mut)}
.eye input{width:16px;height:16px}
.live{display:flex;align-items:center;gap:8px;font-size:15px;padding:10px;border-radius:8px;background:#0b1220}
.live #ms{margin-left:auto;font-size:12px;color:var(--mut)}
.dot{width:12px;height:12px;border-radius:50%;background:#1d4ed8;flex:none;transition:background .2s}
.heard{font-size:13px;color:var(--mut);margin-top:8px;word-break:break-word}
.heard b{color:var(--tx)}
.vu{position:relative;height:16px;background:#0b1220;border-radius:8px;overflow:hidden;margin-top:6px;border:1px solid #334155}
.vubar{height:100%;width:0;background:linear-gradient(90deg,#16a34a,#f59e0b);transition:width .12s}
.vumark{position:absolute;top:0;bottom:0;width:2px;background:#f87171}
</style></head><body>
<div class="card">
<h1>&#127908; Asistente de Voz ESP32-S3</h1>
<p class="sub">Configura la conexion y las cuentas. Todo se guarda en el dispositivo.</p>
<div class="warn" id="lastfail" style="display:none"></div>
<div id="live" style="display:none">
  <h2>En vivo</h2>
  <div class="live"><span class="dot" id="dot"></span><b id="est">reposo</b><span id="ms"></span></div>
  <div class="heard">Ultimo texto oido: <b id="oido">—</b></div>
  <div class="heard">Ultima accion: <b id="acc">—</b></div>
  <div class="heard" id="hint"></div>

  <h2>Microfono</h2>
  <div class="heard">Nivel de sonido (la marca es el umbral que dispara la grabacion):</div>
  <div class="vu"><div class="vubar" id="vubar"></div><div class="vumark" id="vumark"></div></div>
  <div class="heard"><span id="vunum">—</span></div>
  <div class="heard" id="pico"></div>
  <a href="/escuchar" style="display:block;text-align:center;text-decoration:none;margin-top:10px;padding:12px;border-radius:10px;background:#334155;color:var(--tx);font-weight:700;font-size:15px">&#127911; Grabar y escuchar lo que oye la placa</a>
</div>
<form id="f">
<h2>Red WiFi (solo 2.4 GHz)</h2>
<button type="button" class="btn2" id="scan">&#128260; Buscar redes</button>
<ul id="nets"></ul>
<label>Nombre de red (SSID)</label>
<input type="text" id="ssid" name="ssid" required autocapitalize="off" autocorrect="off" spellcheck="false">
<label>Contrase&ntilde;a WiFi</label>
<input type="password" id="pass" name="pass" autocapitalize="off" autocorrect="off" spellcheck="false">
<div class="eye"><input type="checkbox" id="showpass"><label for="showpass" style="margin:0">Ver contrase&ntilde;a (comprueba que no tenga espacios)</label></div>

<h2>wit.ai (voz a texto)</h2>
<label>Server Access Token</label>
<input type="password" id="wit" name="wit" autocapitalize="off" autocorrect="off" spellcheck="false">
<small>Dejalo vacio para conservar el actual.</small>

<h2>Adafruit IO (MQTT)</h2>
<label>Usuario</label>
<input type="text" id="aioUser" name="aioUser" autocapitalize="off" autocorrect="off" spellcheck="false">
<label>Active Key</label>
<input type="password" id="aioKey" name="aioKey" autocapitalize="off" autocorrect="off" spellcheck="false">

<h2>Activacion por voz</h2>
<label>Palabra de activacion (wake word)</label>
<input type="text" id="wakeWord" name="wakeWord">
<div class="row"><input type="checkbox" id="requireWake"><label for="requireWake" style="margin:0">Exigir wake word antes del comando</label></div>

<button type="submit" id="save">&#128190; Guardar y conectar</button>
<div class="msg" id="msg"></div>
</form>
</div>
<script>
const $=id=>document.getElementById(id);
const msg=$('msg');
function show(color,html){msg.style.display='block';msg.style.background=color;msg.innerHTML=html;}
function load(){fetch('/config').then(r=>r.json()).then(c=>{
  $('ssid').value=c.ssid||'';$('aioUser').value=c.aioUser||'';
  $('wakeWord').value=c.wakeWord||'computadora';$('requireWake').checked=!!c.requireWake;
  if(c.hasPass)$('pass').placeholder='(guardada, '+c.passLen+' caracteres - dejar vacio para conservar)';
  if(c.hasWit)$('wit').placeholder='(sin cambios)';
  if(c.hasKey)$('aioKey').placeholder='(sin cambios)';
  if(c.lastFail){$('lastfail').style.display='block';
    $('lastfail').innerHTML='&#9888; <b>El ultimo intento de conexion fallo:</b><br>'+c.lastFail;}
}).catch(()=>{});}
$('showpass').onchange=function(){$('pass').type=this.checked?'text':'password';};

// Panel en vivo: solo tiene sentido cuando la placa ya esta en marcha (no en el AP).
const COLOR={reposo:'#1d4ed8',grabando:'#16a34a',escuchando:'#06b6d4',
             pensando:'#f59e0b',listo:'#a855f7',error:'#dc2626'};
const ROTULO={reposo:'En reposo (esperando voz)',grabando:'Grabando tu frase',
              escuchando:'Te escucho, dime la orden',pensando:'Procesando en wit.ai',
              listo:'Comando reconocido',error:'No se entendio'};
function vivo(){
  fetch('/estado').then(r=>r.json()).then(s=>{
    $('live').style.display='block';
    $('dot').style.background=COLOR[s.estado]||'#1d4ed8';
    $('est').textContent=ROTULO[s.estado]||s.estado;
    $('ms').textContent=s.ms?('ultimo ciclo: '+(s.ms/1000).toFixed(1)+' s'):'';
    $('oido').textContent=s.texto||'—';
    $('acc').textContent=s.accion||'—';
    $('hint').innerHTML=s.reqWake?('Di <b>'+s.wake+'</b> y la orden seguida, ej: "'+s.wake+', pon el brillo a 50".'):'Wake word desactivada: habla directamente.';
    // Vumetro: escala hasta 4x el umbral, con la marca roja en el umbral.
    const tope=Math.max(s.umbral*4,1000);
    $('vubar').style.width=Math.min(100,s.nivel*100/tope)+'%';
    $('vumark').style.left=Math.min(100,s.umbral*100/tope)+'%';
    $('vunum').textContent='nivel '+s.nivel+'  ·  umbral '+s.umbral+'  ·  ruido de fondo '+s.ruido;
    if(s.audio>0){
      let v='Ultima grabacion: '+s.seg+' s, pico <b>'+s.pico+'</b> / 32767 ';
      if(s.pico<3000) v+='— <b style="color:#f87171">muy bajo</b>: acercate al microfono o sube MIC_GAIN';
      else if(s.pico>30000) v+='— <b style="color:#f87171">satura</b>: baja MIC_GAIN';
      else v+='— <b style="color:#4ade80">nivel bueno</b>';
      $('pico').innerHTML=v;
    }
  }).catch(()=>{});
  setTimeout(vivo,600);
}
vivo();
$('scan').onclick=function(){this.textContent='Buscando...';
  fetch('/scan').then(r=>r.json()).then(l=>{
    l.sort((a,b)=>b.r-a.r);const ul=$('nets');ul.innerHTML='';
    l.forEach(n=>{const li=document.createElement('li');
      li.innerHTML='<span>'+(n.e?'\u{1F512} ':'\u{1F4F6} ')+n.s+'</span><span>'+n.r+' dBm</span>';
      li.onclick=()=>{[...ul.children].forEach(x=>x.className='');li.className='sel';
                      $('ssid').value=n.s;$('pass').focus();};ul.appendChild(li);});
    this.textContent='\u{1F504} Buscar redes';
  }).catch(()=>{this.textContent='\u{1F504} Buscar redes';});};

// Tras guardar, la placa prueba la red con el punto de acceso encendido y
// aqui preguntamos el resultado hasta saber si conecto o por que fallo.
function poll(){
  fetch('/status').then(r=>r.json()).then(s=>{
    if(s.state==='connecting'){show('#334155','&#8987; '+s.msg+'<br><small>Puede tardar hasta 45 s. No cierres esta pagina.</small>');setTimeout(poll,1500);}
    else if(s.state==='connected'){
      show('#065f46','&#9989; <b>Conectado.</b><br>Abre el asistente en <b>http://'+s.ip+'</b> o en <b>http://'+s.host+
        '</b> desde tu red normal.<br><small>La placa se reinicia ahora; vuelve a tu WiFi de siempre.</small>');
      $('save').disabled=false;}
    else if(s.state==='failed'){
      show('#7f1d1d','&#10060; <b>No se pudo conectar.</b><br>'+s.msg+
        '<br><small>Corrige los datos y vuelve a guardar. El punto de acceso sigue abierto.</small>');
      $('save').disabled=false;}
    else{setTimeout(poll,1500);}
  }).catch(()=>setTimeout(poll,2000));   // el AP se reinicia al cambiar de canal
}
$('f').onsubmit=function(e){e.preventDefault();
  const p=new URLSearchParams();p.append('ssid',$('ssid').value.trim());
  if($('pass').value)p.append('pass',$('pass').value);
  if($('wit').value)p.append('wit',$('wit').value);
  p.append('aioUser',$('aioUser').value);
  if($('aioKey').value)p.append('aioKey',$('aioKey').value);
  p.append('wakeWord',$('wakeWord').value);
  if($('requireWake').checked)p.append('requireWake','1');
  $('save').disabled=true;
  show('#334155','&#128190; Guardando...');
  fetch('/save',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:p.toString()})
   .then(r=>r.json()).then(r=>{
     if(r.testing){show('#334155','&#8987; Probando la conexion...');setTimeout(poll,1500);}
     else{show('#065f46','&#9989; Guardado. Reiniciando...');}
   })
   .catch(()=>{show('#334155','&#8987; Guardado. Comprobando conexion...');setTimeout(poll,2000);});};
load();
</script>
</body></html>
)HTML";

// Pagina minima para ESCUCHAR lo que grabo la placa. Sin sondeos de estado
// compitiendo por la conexion: solo el reproductor, grabar y descargar.
static const char ESCUCHAR_HTML[] PROGMEM = R"HTML(
<!DOCTYPE html><html lang="es"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Escuchar - Asistente de Voz</title>
<style>
body{margin:0;font-family:system-ui,Segoe UI,Roboto,sans-serif;background:#0f172a;color:#e2e8f0;padding:16px}
.card{max-width:460px;margin:0 auto;background:#1e293b;border-radius:16px;padding:20px}
h1{font-size:20px;margin:0 0 6px}
p{font-size:14px;color:#94a3b8;line-height:1.5}
audio{width:100%;margin:14px 0}
button,a.btn{display:block;width:100%;box-sizing:border-box;text-align:center;text-decoration:none;margin-top:10px;padding:14px;border:0;border-radius:10px;background:#38bdf8;color:#082f49;font-weight:700;font-size:16px;cursor:pointer}
a.btn,button.b2{background:#334155;color:#e2e8f0}
#msg{margin-top:12px;padding:10px;border-radius:8px;background:#0b1220;font-size:14px;min-height:20px}
a.back{color:#38bdf8;font-size:13px}
</style></head><body>
<div class="card">
<h1>&#127911; Lo que oye la placa</h1>
<p>Pulsa <b>Grabar</b>, habla durante 5 segundos y luego dale a play. Si aqui te entiendes, wit.ai tambien.</p>
<audio id="au" controls preload="none"></audio>
<button id="rec">&#127908; Grabar 5 s</button>
<a class="btn" id="dl" href="/audio.wav" download="grabacion.wav">&#11015; Descargar WAV</a>
<div id="msg">Cargando...</div>
<p><a class="back" href="/">&larr; Volver a la configuracion</a></p>
</div>
<script>
const $=id=>document.getElementById(id), au=$('au'), msg=$('msg');
function cargar(){
  fetch('/estado').then(r=>r.json()).then(s=>{
    if(s.audio>0){
      au.src='/audio.wav?t='+Date.now(); au.load();
      msg.textContent='Grabacion de '+s.seg+' s lista (pico '+s.pico+'/32767). Dale a play.';
    } else msg.textContent='Todavia no hay nada grabado. Pulsa Grabar.';
  }).catch(()=>{msg.textContent='No se pudo consultar la placa.';});
}
$('rec').onclick=function(){
  const b=this; b.disabled=true;
  let t=5; b.textContent='Grabando... habla ahora ('+t+')';
  const tick=setInterval(()=>{t--; if(t>0) b.textContent='Grabando... habla ahora ('+t+')';
                              else b.textContent='Procesando...';},1000);
  fetch('/grabar').then(()=>setTimeout(()=>{clearInterval(tick);cargar();
      b.disabled=false;b.textContent='\u{1F3A4} Grabar 5 s';},8500))
  .catch(()=>{clearInterval(tick);b.disabled=false;b.textContent='\u{1F3A4} Grabar 5 s';msg.textContent='Error al pedir la grabacion.';});
};
au.onerror=()=>{msg.textContent='El navegador no pudo reproducirlo. Usa "Descargar WAV" y abrelo con cualquier reproductor.';};
cargar();
</script>
</body></html>
)HTML";
