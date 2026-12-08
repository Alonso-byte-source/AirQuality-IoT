
/* ===== 1) CONFIGURACIÓN — edita esto primero ===== */
const CFG = {
  MODO: 'LIVE',          // 'LIVE' = datos reales de tu Flask
  API: '',               // '' si el HTML lo sirve el mismo Flask; si no, ej. 'http://192.168.1.50:5000'
  DEVICE_ID: 1,          // device_id que envía el ESP32
  POLL_MS: 5000,         // consulta al servidor cada 5 s
  STALE_S: 90,           // sin medición nueva en 90 s → "Sin datos recientes"
  SAMPLE_S: 30,          // el ESP32 envía cada 30 s
  ON: 0.50, OFF: 0.49    // umbrales de histéresis del firmware
};

/* ===== 2) CAPA DE DATOS ===== */
const $ = s => document.querySelector(s), $$ = s => [...document.querySelectorAll(s)];
const clamp = (v, a, b) => Math.min(b, Math.max(a, v)), nrm = (v, a, b) => clamp((v - a) / (b - a), 0, 1), sig = z => 1 / (1 + Math.exp(-z));
const truthy = v => v === true || v === 1 || v === '1' || v === 'true';

/* Normaliza una fila de MySQL/Flask. Ajusta los nombres si tu SELECT usa otros (p. ej. fecha en vez de created_at) */
const norm = m => ({ id: Number(m.MeasurementID), dev: Number(m.DeviceID), eco2: Number(m.eCO2), tvoc: Number(m.TVOC), pm25: Number(m.PM25), pm10: Number(m.PM10), p: Number(m.Prediction), relay: truthy(m.RelayStatus), ts: new Date(m.MeasurementDate).getTime() });

let S = { pm25: 30, pm10: 42, eco2: 700, tvoc: 150, relay: false, id: 0 };
function simStep(ts) {
  S.pm25 = clamp(S.pm25 + (Math.random() - .5) * 14, 5, 140); S.pm10 = clamp(S.pm25 * 1.4 + (Math.random() - .5) * 10, 5, 150);
  S.eco2 = clamp(S.eco2 + (Math.random() - .5) * 120, 400, 1900); S.tvoc = clamp(S.tvoc + (Math.random() - .5) * 80, 0, 1800);
  const p = sig(8 * (.5 * nrm(S.pm25, 0, 150) + .2 * nrm(S.pm10, 0, 150) + .2 * nrm(S.eco2, 400, 2000) + .1 * nrm(S.tvoc, 0, 2000) - .3));
  if (p > CFG.ON) S.relay = true; else if (p < CFG.OFF) S.relay = false;
  return { id: ++S.id, dev: 1, eco2: S.eco2, tvoc: S.tvoc, pm25: S.pm25, pm10: S.pm10, p, relay: S.relay, ts };
}
const API = {
  async mediciones() {                                   // 🔌 GET /api/measurements → últimas 100
    if (CFG.MODO === 'DEMO') { if (!M.length) for (let i = 99; i >= 0; i--) M.push(simStep(Date.now() - i * CFG.SAMPLE_S * 1000)); else M.push(simStep(Date.now())); return M.slice(-100); }
    const r = await fetch(CFG.API + '/api/measurements', {cache:'no-store', signal:AbortSignal.timeout(8000)}); if (!r.ok) throw new Error('HTTP ' + r.status);
    const j = await r.json(), a = Array.isArray(j) ? j : (j.measurements || []);
    return a.map(norm).filter(m => m.dev === CFG.DEVICE_ID && [m.id,m.eco2,m.tvoc,m.pm25,m.pm10,m.p,m.ts].every(Number.isFinite)).sort((x, y) => x.id - y.id);
  },
  async dispositivo() {                                  // 🔌 GET /api/devices
    if (CFG.MODO === 'DEMO') return { name: 'Estación 1' };
    const r = await fetch(CFG.API + '/api/devices'); if (!r.ok) throw new Error('HTTP ' + r.status); const j = await r.json(), a = Array.isArray(j) ? j : (j.devices || []);
    const d = a.find(x => Number(x.DeviceID) === CFG.DEVICE_ID); return d ? { name: d.Name || 'Estación ' + CFG.DEVICE_ID } : null;
  }
};

/* ===== 3) LÓGICA ===== */
const titles = { inicio: 'Dashboard', historico: 'Histórico y Detalles', sistema: 'Sistema y Red Neuronal', alertas: 'Alertas y Configuración' };
let M = [], rango = 100, lastId = null, lastNew = null, srvOk = false, avisado = 0;

function go(s) { $$('.screen').forEach(e => e.classList.toggle('on', e.id === s)); $$('#nav button').forEach(b => b.classList.toggle('on', b.dataset.s === s)); $('#title').textContent = titles[s]; $('main').scrollTop = 0;
  if (s === 'alertas') $('#bell').classList.remove('has'); draw(); }
$$('#nav button').forEach(b => b.onclick = () => go(b.dataset.s));
function toast(t) { const e = $('#toast'); e.textContent = t; e.classList.add('show'); setTimeout(() => e.classList.remove('show'), 2000); }

const fresh = () => CFG.MODO === 'DEMO' || (srvOk && lastNew !== null && (Date.now() - lastNew) / 1000 < CFG.STALE_S);

function estado() { const ok = fresh(), p = $('#modePill'), b = $('#conn');
  p.className = 'pill ' + (CFG.MODO === 'DEMO' ? 'demo' : ok ? 'live' : 'off'); p.textContent = CFG.MODO === 'DEMO' ? 'DEMO' : ok ? 'EN VIVO' : srvOk && lastNew === null ? 'ESPERANDO' : 'SIN DATOS';
  b.className = 'btn' + (ok ? '' : ' off');
  b.textContent = ok ? '● Mediciones recientes · WiFi/HTTP' : srvOk ? (lastNew === null ? '○ Esperando nueva medición' : '○ Sin datos recientes') : '○ Servidor sin respuesta';
  $('#devSt').textContent = ok ? 'Vinculado' : 'Sin señal'; }

function draw() {
  const l = M.at(-1); estado(); if (!l) return;
  $('#aqi').textContent = l.pm25.toFixed(1);
  $('#arc').style.stroke = 'var(--g)';
  $('#arc').style.strokeDashoffset = 251 * (1 - clamp(l.pm25 / 150, 0, 1));
  $('#pm25').textContent = l.pm25.toFixed(0) + ' µg/m³'; $('#pm10').textContent = l.pm10.toFixed(0) + ' µg/m³';
  $('#eco2').textContent = l.eco2.toFixed(0); $('#tvoc').textContent = l.tvoc.toFixed(0);
  $('#rlTxt').textContent = 'Filtro ' + (l.relay ? 'encendido' : 'apagado'); $('#rlSub').textContent = 'Salida de la red: ' + l.p.toFixed(3); $('#rlDot').className = 'dot' + (l.relay ? ' al' : '');
  const s = M.slice(-24).map(m => m.pm25), mx = Math.max(...s) * 1.1 || 1, pts = s.map((v, i) => `${i * (300 / Math.max(s.length - 1, 1))},${95 - v / mx * 85}`).join(' ');
  $('#trend').innerHTML = `<polyline points="${pts}" fill="none" stroke="#2fd37a" stroke-width="2.5"/><polygon points="0,100 ${pts} 300,100" fill="#2fd37a22"/>`;
  if ($('#historico').classList.contains('on')) hist();
  if ($('#sistema').classList.contains('on')) sistema();
  if ($('#alertas').classList.contains('on')) alertas();
}

function hist() { const H = M.slice(-rango); if (!H.length) return;
  const mx = Math.max(...H.flatMap(o => [o.pm25,o.pm10]), 1) * 1.15, w = 300 / H.length; let s = '';
  [0, 1, 2, 3].forEach(i => s += `<line x1="0" x2="300" y1="${i * 40 + 5}" y2="${i * 40 + 5}" stroke="#1d4651"/>`);
  H.forEach((o, i) => s += `<rect x="${i * w + w * .15}" y="${145 - o.pm25 / mx * 140}" width="${w * .7}" height="${o.pm25 / mx * 140}" rx="1.5" fill="#2fd37a"/>`);
  s += `<polyline fill="none" stroke="#9bd7b0" stroke-width="2" points="${H.map((o, i) => `${i * w + w / 2},${145 - o.pm10 / mx * 140}`).join(' ')}"/>`; $('#bars').innerHTML = s;
  const v = H.map(o => o.pm25), avg = v.reduce((a, b) => a + b) / v.length;
  $('#sAvg').textContent = avg.toFixed(1); $('#sMax').textContent = Math.max(...v).toFixed(0) + ' µg/m³'; $('#sMin').textContent = Math.min(...v).toFixed(0) + ' µg/m³';
  $('#histMsg').textContent = `Promedio de PM2.5: ${avg.toFixed(1)} µg/m³ en ${H.length} registros. No equivale a un índice sanitario.`; }
$$('#rangeChips .chip').forEach(b => b.onclick = () => { $$('#rangeChips .chip').forEach(e => e.classList.remove('on')); b.classList.add('on'); rango = +b.dataset.r; hist(); });
function exportCSV() { if (!M.length) return toast('Sin datos para exportar');
  const csv = 'id,timestamp,eco2,tvoc,pm25,pm10,prediction,relay\n' + M.slice(-rango).map(o => [o.id, new Date(o.ts).toISOString(), o.eco2, o.tvoc, o.pm25, o.pm10, o.p, o.relay ? 1 : 0].join(',')).join('\n');
  const a = document.createElement('a'); a.href = URL.createObjectURL(new Blob([csv], { type: 'text/csv' })); a.download = 'airquality_mediciones.csv'; a.click(); toast('Datos exportados'); }

function sistema() { const l = M.at(-1); if (!l) return;
  $('#pVal').innerHTML = `${l.p.toFixed(3)} <span style="font-size:14px;color:${l.relay ? 'var(--o)' : 'var(--g)'}">${l.relay ? 'Filtro ON' : 'Filtro OFF'}</span>`; $('#pFill').style.width = clamp(l.p, 0, 1) * 100 + '%';
  const y = v => 110 - v * 100, w = 300 / Math.max(M.length - 1, 1);
  $('#pChart').innerHTML = [CFG.OFF, CFG.ON].map(t => `<line x1="0" x2="300" y1="${y(t)}" y2="${y(t)}" stroke="#f5c542" stroke-dasharray="4 3"/>`).join('') +
    `<polyline fill="none" stroke="#ff8a3d" stroke-width="2" opacity=".8" points="${M.map((m, i) => `${i * w},${m.relay ? 8 : 114}`).join(' ')}"/>` +
    `<polyline fill="none" stroke="#2fd37a" stroke-width="2" points="${M.map((m, i) => `${i * w},${y(clamp(m.p, 0, 1))}`).join(' ')}"/>`;
  let con = 0, sin = 0; for (let i = 1; i < M.length; i++) { if (M[i].relay !== M[i - 1].relay) con++; if ((M[i].p > CFG.ON) !== (M[i - 1].p > CFG.ON)) sin++; }
  const esp = M.length > 1 ? Math.round((M.at(-1).ts - M[0].ts) / (CFG.SAMPLE_S * 1000)) + 1 : 1;
  $('#vCon').textContent = con; $('#vSin').textContent = sin; $('#vCov').textContent = M.length + '/' + esp;
  $('#vNote').textContent = `Ventana de ${M.length} mediciones. "Recibidas" compara contra las esperadas a 1 cada ${CFG.SAMPLE_S} s; para el % de respuestas 201 en 24 h usa el log del servidor.`;
  const f = fresh(), ok = (c, n, d) => `<div><span class="dot ${c ? (n === 'al' ? 'al' : 'on') : ''}"></span><span>${n === 'al' ? 'Alerta' : n}<br><small>${d}</small></span></div>`;
  $('#leds').innerHTML = [ok(f, 'ESP32', 'GPIO 18'), ok(f, 'WiFi', 'GPIO 19'), ok(f && l.eco2 >= 400, 'CCS811', 'GPIO 23'), ok(f && l.pm25 >= 0, 'SDS011', 'GPIO 26'),
    ok(f, 'Procesamiento', 'GPIO 27'), `<div><span class="dot ${l.relay ? 'al' : ''}"></span><span>Alerta<br><small>GPIO 32 · relevador</small></span></div>`, ok(f, 'Servidor', 'GPIO 33')].join(''); }

const cfgGuardada = () => { try { return JSON.parse(localStorage.getItem('cfg_airquality')) || {}; } catch (e) { return {}; } };
const cfg = () => ({ umbral_pm25: +$('#thr').value, umbral_eco2: +$('#thrC').value, ...Object.fromEntries($$('.sw').map(s => [s.dataset.k, s.classList.contains('on')])) });
function guardar() { try { localStorage.setItem('cfg_airquality', JSON.stringify(cfg())); } catch (e) {} }   // Preferencias locales: el backend actual no tiene endpoint de configuración

function alertas() { const t = +$('#thr').value, c = +$('#thrC').value;
  const ev = M.filter(m => m.pm25 > t || m.eco2 > c).slice(-5).reverse();
  $('#alist').innerHTML = ev.map(m => { const pm = m.pm25 > t, rojo = pm ? m.pm25 > t * 1.5 : m.eco2 > c * 1.5, hora = new Date(m.ts).toLocaleTimeString('es-MX', { hour: '2-digit', minute: '2-digit' });
    return `<div class="al">${rojo ? '🔴' : '🟡'} ${pm ? `PM2.5 = ${m.pm25.toFixed(0)} µg/m³` : `eCO₂ = ${m.eco2.toFixed(0)} ppm`} a las ${hora}</div>`; }).join('') || '<div class="al">Sin alertas</div>'; }
$$('.sw').forEach(s => { s.onclick = () => { s.classList.toggle('on'); s.setAttribute('aria-checked',s.classList.contains('on')); guardar(); }; s.onkeydown = e => { if (e.key === ' ' || e.key === 'Enter') { e.preventDefault(); s.click(); } }; });
$('#thr').oninput = e => { $('#thrV').textContent = e.target.value; alertas(); }; $('#thrC').oninput = e => { $('#thrCV').textContent = e.target.value; alertas(); };
$('#thr').onchange = $('#thrC').onchange = guardar;
(() => { const c = cfgGuardada(); if (c.umbral_pm25) { $('#thr').value = c.umbral_pm25; $('#thrV').textContent = c.umbral_pm25; } if (c.umbral_eco2) { $('#thrC').value = c.umbral_eco2; $('#thrCV').textContent = c.umbral_eco2; }
  $$('.sw').forEach(s => { if (s.dataset.k in c) s.classList.toggle('on', c[s.dataset.k]); }); })();

/* ===== 4) TIEMPO REAL ===== */
async function tick() {
  try { const prev = lastId; M = await API.mediciones(); srvOk = true; const l = M.at(-1); if (!l) { draw(); return; }
    if (l.id !== lastId) { lastId = l.id; if (prev !== null || CFG.MODO === 'DEMO') lastNew = Date.now();
      if (prev !== null && $('[data-k=alertas_tiempo_real]').classList.contains('on') && (l.pm25 > +$('#thr').value || l.eco2 > +$('#thrC').value) && Date.now() - avisado > 15000) { avisado = Date.now(); toast('⚠️ Medición sobre el umbral local'); $('#bell').classList.add('has'); } }
  } catch (e) { console.warn(e); srvOk = false; }
  draw();
}
setInterval(() => { if (CFG.MODO === 'LIVE' && !fresh()) { estado(); if (lastNew !== null && !fresh() && $('[data-k=alerta_desconexion]').classList.contains('on') && Date.now() - avisado > 60000) { avisado = Date.now(); toast('Sin mediciones recientes'); } } }, 5000);
API.dispositivo().then(d => { if (d) $('#devName').textContent = d.name; }).catch(() => {});
async function poll(){ await tick(); setTimeout(poll, CFG.MODO === 'DEMO' ? 3000 : CFG.POLL_MS); }
poll();

$$('.sw').forEach(s => s.setAttribute('aria-checked',s.classList.contains('on')));
