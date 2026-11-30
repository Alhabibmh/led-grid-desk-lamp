// One-time WiFi setup page, shown while the board runs its own "LED-Grid-Setup" network.
#pragma once
static const char SETUP_HTML[] = R"HTML(<!doctype html><html><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>LED Grid setup</title>
<style>
body{margin:0;background:#07070d;color:#f2f2f7;font:16px -apple-system,system-ui,sans-serif;padding:24px 16px}
h1{font-size:24px;margin:0 0 4px}p{color:#9a9ab0;margin:0 0 20px;font-size:14px}
.net{display:flex;justify-content:space-between;width:100%;padding:14px 16px;margin-bottom:8px;border-radius:14px;
background:rgba(255,255,255,.06);border:1px solid rgba(255,255,255,.1);color:inherit;font:inherit;text-align:left}
.net small{color:#9a9ab0}
label{display:block;font-size:13px;color:#9a9ab0;margin:18px 0 6px}
input{width:100%;box-sizing:border-box;padding:14px;border-radius:12px;border:1px solid rgba(255,255,255,.15);
background:rgba(255,255,255,.05);color:#fff;font:inherit}
button.go{width:100%;margin-top:22px;padding:15px;border:0;border-radius:14px;font:600 16px inherit;
background:linear-gradient(135deg,#2ef2b5,#7b5cff);color:#05050a}
</style></head><body>
<h1>LED Grid setup</h1>
<p>Pick your home WiFi and type its password. The grid saves it and restarts.</p>
<div id="nets">Scanning…</div>
<form method="POST" action="/save">
<label>Network name</label><input name="ssid" id="ssid" autocapitalize="off" autocorrect="off" required>
<label>Password</label><input name="pass" id="pass" type="password">
<button class="go" type="submit">Save and connect</button>
</form>
<script>
fetch('/scan').then(r=>r.json()).then(l=>{const d=document.getElementById('nets');
if(!l.length){d.textContent='No networks found. Type the name below.';return}
d.innerHTML='';l.forEach(n=>{const b=document.createElement('button');b.className='net';b.type='button';
b.innerHTML='<span></span><small></small>';b.firstChild.textContent=n.ssid;
b.lastChild.textContent=(n.lock?'🔒 ':'')+(n.rssi>-60?'strong':n.rssi>-75?'good':'weak');
b.onclick=()=>{document.getElementById('ssid').value=n.ssid;document.getElementById('pass').focus()};d.appendChild(b)})})
.catch(()=>{document.getElementById('nets').textContent=''});
</script></body></html>)HTML";

static const char SAVED_HTML[] = R"HTML(<!doctype html><html><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>Saved</title>
<style>body{margin:0;background:#07070d;color:#f2f2f7;font:16px -apple-system,system-ui,sans-serif;padding:24px 16px}
p{color:#9a9ab0}</style></head><body><h1>Saved</h1>
<p>The grid is restarting and joining your WiFi. Switch your phone back to your home WiFi,
then open the LED Grid app. It finds the board at <b>ledgrid.local</b>.</p></body></html>)HTML";
