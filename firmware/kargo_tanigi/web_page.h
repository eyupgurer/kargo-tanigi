// Cihazin sundugu tek sayfalik arayuz (internet gerektirmez, harici dosya yuklemez).
#pragma once
#include <Arduino.h>

static const char PAGE_HTML[] PROGMEM = R"KTHTML(<!doctype html>
<html lang="tr"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Kargo Tanığı</title>
<style>
:root{--bg:#f4f5f7;--card:#fff;--ink:#1c2430;--mut:#667085;--line:#e2e5ea;--acc:#1f5f8b;--ok:#1a7f4b;--warn:#b7791f;--bad:#b42318}
@media(prefers-color-scheme:dark){:root{--bg:#12161c;--card:#1b212a;--ink:#e8ecf1;--mut:#98a2b3;--line:#2c3440;--acc:#6db3e0;--ok:#4cc38a;--warn:#e0a84a;--bad:#f0766a}}
*{box-sizing:border-box}body{margin:0;font:16px/1.45 system-ui,-apple-system,Segoe UI,Roboto,sans-serif;background:var(--bg);color:var(--ink)}
main{max-width:640px;margin:0 auto;padding:14px}
h1{font-size:20px;margin:6px 0 2px}h2{font-size:15px;margin:0 0 8px;color:var(--mut);font-weight:600}
.sub{color:var(--mut);font-size:13px;margin-bottom:10px}
nav{display:flex;gap:6px;margin:10px 0}
nav button{flex:1;padding:9px 4px;border:1px solid var(--line);background:var(--card);color:var(--ink);border-radius:8px;font-size:14px}
nav button.on{background:var(--acc);color:#fff;border-color:var(--acc)}
.card{background:var(--card);border:1px solid var(--line);border-radius:12px;padding:14px;margin-bottom:12px}
.score{display:flex;align-items:center;gap:16px}
.score b{font-size:56px;line-height:1;font-variant-numeric:tabular-nums}
.score span{color:var(--mut);font-size:14px}
.grid{display:grid;grid-template-columns:1fr 1fr;gap:8px}
.kv{border:1px solid var(--line);border-radius:8px;padding:8px}
.kv small{display:block;color:var(--mut);font-size:12px}.kv b{font-size:17px}
ul.tl{list-style:none;margin:0;padding:0}
ul.tl li{display:flex;gap:10px;padding:8px 0;border-top:1px solid var(--line);font-size:14px}
ul.tl li:first-child{border-top:0}
ul.tl time{color:var(--mut);min-width:64px;font-variant-numeric:tabular-nums;font-size:13px}
.tag{display:inline-block;padding:1px 7px;border-radius:99px;font-size:12px;border:1px solid currentColor}
.bad{color:var(--bad)}.warn{color:var(--warn)}.ok{color:var(--ok)}.mut{color:var(--mut)}
button.act,select,input{font:inherit;padding:10px 12px;border-radius:8px;border:1px solid var(--line);background:var(--card);color:var(--ink)}
button.act{background:var(--acc);color:#fff;border-color:var(--acc)}
button.stop{background:var(--bad);border-color:var(--bad);color:#fff}
.row{display:flex;gap:8px;flex-wrap:wrap;align-items:center;margin:8px 0}
table{width:100%;border-collapse:collapse;font-size:14px}td,th{padding:6px 4px;border-top:1px solid var(--line);text-align:left}
p{margin:6px 0}.big{font-size:28px;font-weight:700;font-variant-numeric:tabular-nums}
.hide{display:none}
</style></head><body><main>
<h1>Kargo Tanığı</h1>
<div class="sub" id="sub">Cihaza bağlanılıyor…</div>
<nav><button id="n0" class="on" onclick="tab(0)">Rapor</button><button id="n1" onclick="tab(1)">Veri toplama</button><button id="n2" onclick="tab(2)">Test</button></nav>

<section id="s0">
 <div class="card score"><b id="puan">–</b><div><div id="puanTxt" style="font-weight:600"></div><span>Taşıma puanı (100 üzerinden)</span></div></div>
 <div class="card"><h2>Yolculuk özeti</h2><div id="ozet" class="mut">Yükleniyor…</div></div>
 <div class="card"><div class="grid" id="kv"></div></div>
 <div class="card"><h2>Olaylar</h2><ul class="tl" id="tl"></ul></div>
 <div class="card"><h2>Yolculuk</h2><p class="mut" style="font-size:13px">Yeni yolculuk başlatmak kayıtlı olayları siler ve puanı 100'e döndürür.</p>
 <button class="act stop" onclick="yeni()">Yeni yolculuk başlat</button></div>
</section>

<section id="s1" class="hide">
 <div class="card"><h2>Eğitim verisi kaydı</h2>
  <p class="mut" style="font-size:13px">Etiketi seçip kaydı başlatın, hareketi tekrarlayın, sonra durdurun. Düşme, fırlatma ve devrilmede cihaz her hareketi kendisi yakalar ve 2 saniyelik pencere olarak kaydeder; sayaç her tekrarda 1 artmalıdır.</p>
  <div class="row"><select id="lab"><option value="duragan">durağan</option><option value="elde">elde taşıma</option><option value="arac">araç titreşimi</option><option value="dusme">düşme</option><option value="firlatma">fırlatma</option><option value="devrilme">devrilme</option><option value="diger">diğer (anomali denemesi)</option></select>
  <select id="tur"><option value="surekli">sürekli kayıt</option><option value="olay">olay yakalama</option></select></div>
  <div class="row"><button class="act" id="recBtn" onclick="rec()">Kaydı başlat</button><span id="recInfo" class="big"></span></div>
 </div>
 <div class="card"><h2>Kayıtlı dosyalar</h2><table id="files"></table><p class="mut" id="bos" style="font-size:13px"></p>
 <p class="mut" style="font-size:13px">Bilgisayara aktarmak için bilgisayarı bu WiFi ağına bağlayıp <code>python tools/veri_indir.py</code> çalıştırın.</p></div>
</section>

<section id="s2" class="hide">
 <div class="card"><h2>Değerlendirme testi</h2>
  <p class="mut" style="font-size:13px">Yapacağınız hareketin gerçek etiketini seçin. Cihaz her pencere için yapay zekâ ve eşik tabanlı yöntemin kararını birlikte kaydeder; sonuçlar <code>tools/degerlendir.py</code> ile F1 ve karışıklık matrisine dönüştürülür.</p>
  <div class="row"><select id="gt"><option value="duragan">durağan</option><option value="elde">elde taşıma</option><option value="arac">araç titreşimi</option><option value="dusme">düşme</option><option value="firlatma">fırlatma</option><option value="devrilme">devrilme</option><option value="bilinmeyen">bilinmeyen (eğitimde olmayan hareket)</option></select>
  <button class="act" id="gtBtn" onclick="gtToggle()">Testi başlat</button></div>
  <p>Etkin etiket: <b id="gtNow">yok</b> · kaydedilen satır: <b id="gtN">0</b></p>
  <div class="row"><a href="/eval.csv" download="eval.csv"><button class="act">eval.csv indir</button></a><button class="act stop" onclick="evClear()">Test kaydını sil</button></div>
  <p class="mut" id="yz" style="font-size:13px"></p>
 </div>
</section>
</main>
<script>
const AD={duragan:'Durağan',elde:'Elde taşıma',arac:'Araç titreşimi',dusme:'Düşme',firlatma:'Fırlatma',devrilme:'Devrilme',bilinmeyen:'Bilinmeyen hareket',yok:'–'};
const YON={duz:'Düz',ters:'Ters',yan:'Yan'};
let st=null,ev=[],cur=0;
const $=id=>document.getElementById(id);
function tab(i){cur=i;for(let k=0;k<3;k++){$('s'+k).classList.toggle('hide',k!=i);$('n'+k).classList.toggle('on',k==i)}if(i==1)files()}
async function j(u,m){const r=await fetch(u,{method:m||'GET'});if(!r.ok)throw new Error(await r.text());return r.json()}
function sure(s){s=Math.round(s);if(s<60)return s+' sn';const m=Math.floor(s/60);if(m<60)return m+' dk '+(s%60)+' sn';return Math.floor(m/60)+' sa '+(m%60)+' dk'}
function zaman(e){let t=e.t;if(!t&&st&&st.t&&e.boot==st.boot)t=Math.round(st.t-(st.up-e.up)/1000);if(t&&e.once)t-=Math.round(e.once/1000);
 if(t){const d=new Date(t*1000);return d.toLocaleTimeString('tr-TR',{hour:'2-digit',minute:'2-digit',second:'2-digit'})}
 const s=Math.floor((e.up-(e.once||0))/1000);return '+'+String(Math.floor(s/60)).padStart(2,'0')+':'+String(s%60).padStart(2,'0')}
// Ayni acilis icinde, bir durumun bir sonraki degisime kadar surdugu sureyi toplar
function sureler(tur,alan){const out={},son={};ev.forEach(e=>{son[e.boot]=Math.max(son[e.boot]||0,e.up)});if(st)son[st.boot]=Math.max(son[st.boot]||0,st.up);
 const l=ev.filter(e=>e.k==tur);l.forEach((e,i)=>{const n=l[i+1];const bit=(n&&n.boot==e.boot)?n.up:son[e.boot];out[e[alan]]=(out[e[alan]]||0)+Math.max(0,bit-e.up)/1000});return out}
function olayMetni(e){
 if(e.k=='olay'){let s=AD[e.cls]||e.cls;if(e.cls=='dusme'&&e.h)s+=' · yaklaşık '+Math.round(e.h)+' cm';if(e.cls=='firlatma'&&e.ff)s+=' · '+(e.ff/1000).toFixed(2)+' sn havada';if(e.g)s+=' · '+e.g.toFixed(1)+' g';return[s,e.cls=='devrilme'||e.cls=='bilinmeyen'?'warn':'bad']}
 if(e.k=='durum')return[(AD[e.cls]||e.cls)+' başladı',e.cls=='bilinmeyen'?'warn':'mut'];
 if(e.k=='yon')return['Yön: '+(YON[e.yon]||e.yon),e.yon=='ters'?'bad':'mut'];
 if(e.k=='isik')return[e.acik?'Kutu açıldı (ışık algılandı)':'Kutu kapandı'+(e.pen?' — yolda açılıp kapatıldı':''),e.acik||e.pen?'warn':'mut'];
 if(e.k=='ortam')return['Ortam: '+e.T+' °C, %'+e.H+' nem'+(e.uyari?' — sınır dışı':''),e.uyari?'warn':'mut'];
 if(e.k=='boot')return['Cihaz yeniden başladı ('+e.neden+')','mut'];
 return[e.k,'mut']}
function ciz(){
 if(!st)return;
 $('sub').textContent='Cihaz '+st.dev+' · yolculuk '+st.trip+(st.bekleyen?' · sunucuya aktarılmayı bekleyen '+st.bekleyen+' olay':' · tüm olaylar sunucuya aktarıldı');
 const pen=ev.reduce((a,e)=>a+(e.pen||0),0),puan=Math.max(0,Math.round(100-pen));
 $('puan').textContent=puan;$('puan').className=puan>=85?'ok':puan>=60?'warn':'bad';
 $('puanTxt').textContent=puan>=85?'Özenli taşınmış':puan>=60?'Orta düzeyde hırpalanmış':'Kötü taşınmış';
 const o=ev.filter(e=>e.k=='olay'),say=c=>o.filter(e=>e.cls==c).length;
 const hmax=Math.max(0,...o.filter(e=>e.cls=='dusme').map(e=>e.h||0));
 const yon=sureler('yon','yon'),dur=sureler('durum','cls');
 const acil=ev.filter(e=>e.k=='isik'&&e.acik).length,kacak=ev.filter(e=>e.k=='isik'&&!e.acik&&e.pen).length;
 const T=ev.filter(e=>e.k=='ortam').map(e=>e.T);if(st.T!=null)T.push(st.T);
 let c=[];
 if(!o.length)c.push('Yolculuk boyunca düşme, fırlatma veya devrilme kaydedilmedi.');
 else{let p=[];if(say('dusme'))p.push(say('dusme')+' düşme'+(hmax?' (en yükseği yaklaşık '+Math.round(hmax)+' cm)':''));if(say('firlatma'))p.push(say('firlatma')+' fırlatma');if(say('devrilme'))p.push(say('devrilme')+' devrilme');if(say('bilinmeyen'))p.push(say('bilinmeyen')+' tanımlanamayan sert hareket');c.push('Paket yolda '+p.join(', ')+' yaşadı.')}
 if(yon.ters>1)c.push('Paket toplam '+sure(yon.ters)+' ters durdu.');
 if(kacak)c.push('Kutu yolda '+kacak+' kez açılıp tekrar kapatıldı.');else if(acil)c.push('Kutu '+acil+' kez açıldı (teslimat açılışı dahil).');
 if(dur.arac||dur.elde)c.push('Araçta '+sure(dur.arac||0)+', elde '+sure(dur.elde||0)+' taşındı.');
 if(ev.some(e=>e.k=='ortam'&&e.uyari))c.push('Sıcaklık veya nem belirlenen sınırların dışına çıktı.');
 $('ozet').innerHTML=c.map(x=>'<p>'+x+'</p>').join('');$('ozet').className='';
 const kv=[['Şu anki durum',AD[st.durum]||st.durum],['Yön',YON[st.yon]||'–'],['Sıcaklık / nem',st.T!=null?st.T+' °C / %'+st.H:'sensör yok'],['Kutu',st.isik?'açık (ışık var)':'kapalı'],['Sıcaklık aralığı',T.length?Math.min(...T)+' – '+Math.max(...T)+' °C':'–'],['Olay sayısı',o.length]];
 $('kv').innerHTML=kv.map(x=>'<div class="kv"><small>'+x[0]+'</small><b>'+x[1]+'</b></div>').join('');
 const l=ev.filter(e=>e.k!='ortam'||e.uyari).slice().reverse();
 $('tl').innerHTML=l.length?l.map(e=>{const m=olayMetni(e);return '<li><time>'+zaman(e)+'</time><span class="'+m[1]+'">'+m[0]+(e.pen?' <span class="tag">−'+e.pen+'</span>':'')+'</span></li>'}).join(''):'<li class="mut">Henüz olay yok.</li>';
 const k=st.mod=='kayit';$('recBtn').textContent=k?'Kaydı durdur':'Kaydı başlat';$('recBtn').className='act'+(k?' stop':'');$('recInfo').textContent=k?st.etiket+': '+st.kayit_n:'';
 $('gtNow').textContent=st.gt||'yok';$('gtN').textContent=st.test_n;$('gtBtn').textContent=st.gt?'Testi durdur':'Testi başlat';$('gtBtn').className='act'+(st.gt?' stop':'');
 $('yz').textContent=st.yz?'Yapay zekâ modeli yüklü.':'Yapay zekâ modeli yüklü değil; cihaz eşik tabanlı yöntemle çalışıyor (config.h → USE_EDGE_IMPULSE).';
}
async function yukle(){try{st=await j('/api/status');const r=await fetch('/api/events');const t=await r.text();ev=t.split('\n').filter(x=>x).map(x=>{try{return JSON.parse(x)}catch(e){return null}}).filter(x=>x);ciz()}catch(e){$('sub').textContent='Cihaza ulaşılamıyor…'}}
async function hizli(){try{st=await j('/api/status');ciz()}catch(e){}}
async function yeni(){if(confirm('Kayıtlı tüm olaylar silinecek ve yeni yolculuk başlayacak. Emin misiniz?')){await j('/api/trip/new','POST');yukle()}}
$('lab').onchange=()=>{$('tur').value=['dusme','firlatma','devrilme'].includes($('lab').value)?'olay':'surekli'};
async function rec(){try{if(st&&st.mod=='kayit'){await j('/api/rec/stop','POST');files()}else await j('/api/rec/start?label='+$('lab').value+'&tur='+$('tur').value,'POST')}catch(e){alert(e.message)}hizli()}
async function files(){try{const r=await j('/api/rec/list');$('files').innerHTML='<tr><th>Dosya</th><th>Pencere</th><th></th></tr>'+r.dosyalar.map(f=>'<tr><td>'+f.ad+'</td><td>'+f.pencere+'</td><td><button onclick="sil(\''+f.ad+'\')">sil</button></td></tr>').join('');$('bos').textContent='Boş alan: '+Math.round(r.bos/1024)+' KB (yaklaşık '+Math.floor(r.bos/2412)+' pencere)'}catch(e){}}
async function sil(f){if(confirm(f+' silinsin mi?')){try{await j('/api/rec/del?f='+f,'POST')}catch(e){alert(e.message)}files()}}
async function gtToggle(){try{await j('/api/eval/set?gt='+(st&&st.gt?'':$('gt').value),'POST')}catch(e){alert(e.message)}hizli()}
async function evClear(){if(confirm('Test kaydı silinsin mi?')){await j('/api/eval/clear','POST');hizli()}}
fetch('/api/time?e='+Math.floor(Date.now()/1000)).finally(yukle);
setInterval(()=>{if(cur==0)yukle()},3000);setInterval(()=>{if(cur!=0)hizli()},1000);
</script></body></html>
)KTHTML";
