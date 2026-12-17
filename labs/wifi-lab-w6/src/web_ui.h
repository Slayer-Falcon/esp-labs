#pragma once

// =============================================================
//  嵌在固件里的两个网页
//   CONTROL_PAGE —— 手机控制面板（正常运行模式）
//   SETUP_PAGE   —— WiFi 配网页面（没连上热点时）
// =============================================================

static const char CONTROL_PAGE[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<meta name="theme-color" content="#0d1117">
<title>新风联动控制</title>
<style>
:root{
  --bg:#0d1117; --card:#161b22; --line:#26303b;
  --txt:#e6edf3; --dim:#8b949e; --green:#3fb950; --red:#f85149;
}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
html,body{margin:0;padding:0}
body{font-family:-apple-system,BlinkMacSystemFont,"PingFang SC","Helvetica Neue","Microsoft YaHei",sans-serif;
  background:var(--bg);color:var(--txt);min-height:100vh;display:flex;justify-content:center;padding:18px}
.app{width:100%;max-width:430px}
header{display:flex;align-items:center;justify-content:space-between;margin-bottom:20px}
h1{font-size:17px;font-weight:600;margin:0;letter-spacing:.3px}
.net{font-size:12px;color:var(--dim);display:flex;align-items:center;gap:6px}
.dot{width:8px;height:8px;border-radius:50%;background:var(--green);display:inline-block;flex:none}
.dot.off{background:var(--red)}
.power{width:100%;aspect-ratio:1;border-radius:50%;border:none;color:#fff;cursor:pointer;
  display:flex;flex-direction:column;align-items:center;justify-content:center;gap:10px;
  background:radial-gradient(circle at 50% 32%,#2d333b,#1c2128);
  box-shadow:inset 0 0 0 2px var(--line);transition:background .25s,box-shadow .25s}
.power.on{background:radial-gradient(circle at 50% 32%,#2ea043,#1b6129);box-shadow:inset 0 0 0 2px var(--green)}
.power:active{transform:scale(.985)}
.power svg{width:46px;height:46px}
.power .lbl{font-size:16px;font-weight:600}
.phase{margin:18px 0 20px;text-align:center}
.phase .name{font-size:20px;font-weight:600}
.phase .sub{font-size:12.5px;color:var(--dim);margin-top:6px;line-height:1.6}
.cards{display:grid;grid-template-columns:1fr 1fr;gap:12px}
.card{background:var(--card);border:.5px solid var(--line);border-radius:14px;padding:13px 14px}
.card .k{font-size:12px;color:var(--dim)}
.card .v{font-size:16px;font-weight:600;margin-top:6px}
.card .v.on{color:var(--green)}
.card .v.off{color:var(--dim)}
.stop{width:100%;margin-top:14px;padding:13px;border-radius:12px;
  border:.5px solid var(--red);background:transparent;color:var(--red);font-size:14px;cursor:pointer}
.stop:active{background:rgba(248,81,73,.1)}
.hint{margin-top:18px;font-size:11.5px;color:var(--dim);text-align:center;line-height:1.75}
</style>
</head>
<body>
<div class="app">
  <header>
    <h1>新风联动控制</h1>
    <div class="net"><span class="dot" id="dot"></span><span id="ip">连接中</span></div>
  </header>

  <button class="power" id="btn">
    <svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.3" stroke-linecap="round">
      <path d="M12 3.5v8.5"/><path d="M6.6 6.9a8 8 0 1 0 10.8 0"/>
    </svg>
    <span class="lbl" id="btnLbl">点击启动</span>
  </button>

  <div class="phase">
    <div class="name" id="phase">读取状态…</div>
    <div class="sub" id="sub">新风机 &nbsp;+&nbsp; 高压静电前置器</div>
  </div>

  <div class="cards">
    <div class="card"><div class="k">高压静电前置器</div><div class="v off" id="ion">关闭</div></div>
    <div class="card"><div class="k">新风机</div><div class="v off" id="fan">停止</div></div>
  </div>

  <button class="stop" id="stop">立即全部关闭（急停）</button>

  <p class="hint">
    开机：先启动静电再开风机，风机带气后静电才有效<br>
    关机：先停风机，静电继续工作 10 秒把余尘抽净再断高压
  </p>
</div>
<script>
var $=function(i){return document.getElementById(i)};
var busy=false;
function render(s){
  $('dot').className='dot'+(s.ip?'':' off');
  $('ip').textContent=s.ip||'离线';
  $('phase').textContent=s.phase;
  var on=!!s.running;
  $('btn').className='power'+(on?' on':'');
  $('btnLbl').textContent=on?'点击关闭':'点击启动';
  $('ion').textContent=s.ion?'通电':'关闭';
  $('ion').className='v '+(s.ion?'on':'off');
  $('fan').textContent=s.fan?'运转':'停止';
  $('fan').className='v '+(s.fan?'on':'off');
  var sub=$('sub');
  if(s.phaseCode===1) sub.textContent='正在建立高压静电，3 秒后启动风机';
  else if(s.phaseCode===2) sub.textContent='风机启动中…';
  else if(s.phaseCode===4) sub.textContent='风机已停，静电继续抽净余尘 10 秒';
  else if(s.phaseCode===5) sub.textContent='静电高压泄放中…';
  else sub.textContent='新风机 + 高压静电前置器';
}
function refresh(){
  fetch('/api/state',{cache:'no-store'})
    .then(function(r){return r.json()})
    .then(render)
    .catch(function(){});
}
function send(path){
  if(busy)return; busy=true;
  fetch(path,{method:'POST'}).catch(function(){}).then(function(){
    setTimeout(function(){busy=false;refresh()},500);
  });
}
$('btn').onclick=function(){send('/api/toggle')};
$('stop').onclick=function(){send('/api/estop')};
refresh(); setInterval(refresh,1000);
</script>
</body>
</html>
)rawliteral";

static const char SETUP_PAGE[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>WiFi 配网</title>
<style>
:root{--bg:#0d1117;--card:#161b22;--line:#26303b;--txt:#e6edf3;--dim:#8b949e;--green:#3fb950}
*{box-sizing:border-box}
body{margin:0;font-family:-apple-system,BlinkMacSystemFont,"PingFang SC","Microsoft YaHei",sans-serif;
  background:var(--bg);color:var(--txt);min-height:100vh;padding:22px;display:flex;justify-content:center}
.w{width:100%;max-width:400px}
h1{font-size:18px;font-weight:600;margin:0 0 6px}
p.sub{font-size:13px;color:var(--dim);margin:0 0 20px;line-height:1.6}
label{font-size:12.5px;color:var(--dim);display:block;margin:14px 0 6px}
select,input{width:100%;padding:11px 12px;font-size:15px;color:var(--txt);background:var(--card);
  border:.5px solid var(--line);border-radius:10px;outline:none;font-family:inherit}
select{margin-bottom:2px}
button{width:100%;margin-top:18px;padding:13px;font-size:15px;font-weight:600;border:none;border-radius:10px;
  background:var(--green);color:#fff;cursor:pointer}
#msg{margin-top:16px;font-size:12.5px;color:var(--dim);white-space:pre-wrap;line-height:1.6}
.hint{margin-top:26px;font-size:11.5px;color:var(--dim);line-height:1.75;border-top:.5px solid var(--line);padding-top:14px}
</style>
</head>
<body>
<div class="w">
  <h1>连接 WiFi</h1>
  <p class="sub">设备已开启配网热点。请用手机连上下面这个热点，然后在同一浏览器里打开本页填写家里的 WiFi。</p>
  <div class="hint" id="apinfo" style="border:none;padding:0;margin:0 0 6px"></div>
  <label>选择 WiFi</label>
  <select id="ssid"><option>正在扫描…</option></select>
  <label>WiFi 密码</label>
  <input id="pass" type="password" placeholder="输入 WiFi 密码" autocomplete="current-password">
  <button onclick="go()">连接</button>
  <div id="msg"></div>
  <div class="hint">如果列表是空的，说明手机还没连上配网热点。请先在手机 WiFi 列表里连上 <b>AirControl-xxxx</b>（密码 <b>air12345</b>），再刷新本页。</div>
</div>
<script>
var $=function(i){return document.getElementById(i)};
fetch('/api/apinfo').then(function(r){return r.json()}).then(function(d){
  $('apinfo').innerHTML='配网热点：<b>'+d.ssid+'</b> &nbsp; 密码：<b>'+d.pass+'</b>';
});
fetch('/api/scan').then(function(r){return r.json()}).then(function(d){
  var s=$('ssid'); s.innerHTML='';
  if(!d.networks.length){ s.innerHTML='<option>没有扫到 WiFi</option>'; return; }
  d.networks.forEach(function(n){
    var o=document.createElement('option');
    o.value=n.ssid; o.textContent=n.ssid+'  ('+n.rssi+' dBm)';
    s.appendChild(o);
  });
}).catch(function(){$('ssid').innerHTML='<option>扫描失败</option>'});
function go(){
  var ssid=$('ssid').value, pass=$('pass').value;
  $('msg').textContent='正在连接 '+ssid+' …';
  fetch('/api/connect',{method:'POST',
    headers:{'Content-Type':'application/x-www-form-urlencoded'},
    body:'ssid='+encodeURIComponent(ssid)+'&pass='+encodeURIComponent(pass)})
    .then(function(r){return r.text()})
    .then(function(t){$('msg').textContent=t});
}
</script>
</body>
</html>
)rawliteral";
