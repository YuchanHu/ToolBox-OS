'use strict';
const $ = (s, el=document) => el.querySelector(s);
const $$ = (s, el=document) => [...el.querySelectorAll(s)];
const colors = ['#83c2ff','#cda2ff','#52dfc9','#ffc16e','#ff897d','#a5d778','#77deea','#f5a9d0'];
const [blue,purple,teal,gold,red,lime,cyan,pink] = colors;
const paths = {
  grid:'M3 3h7v7H3zM14 3h7v7h-7zM3 14h7v7H3zM14 14h7v7h-7z',
  solo:'M22 12a10 10 0 1 1-20 0 10 10 0 0 1 20 0M15 12a3 3 0 1 1-6 0 3 3 0 0 1 6 0',
  help:'M22 12a10 10 0 1 1-20 0 10 10 0 0 1 20 0M9.2 9a2.9 2.9 0 1 1 4.7 2.4Q12 12.4 12 14M12 17h.01',
  expand:'M4 10V4h6m4 0h6v6m0 4v6h-6m-4 0H4v-6',
  back:'m15 5-7 7 7 7', next:'m9 5 7 7-7 7',down:'m5 9 7 7 7-7',
  check:'m4 12 5 5L20 6',cancel:'M5 5l14 14M19 5 5 19',
  list:'M3 5h1m5 0h12M3 12h1m5 0h12M3 19h1m5 0h12',
  flag:'M5 22V4Q8 1 13 4T21 4V15Q18 17 13 15T5 15',
  lap:'M5 22V4h15l-4 5 4 5H5',
  play:'M6 3 20 12 6 21Z',pause:'M8 5v14m8 0V5',
  reset:'M3 10a9 9 0 1 1 2 8M3 4v6h6',
  timer:'M9 2h6M12 5V2M19 7l2-2M12 9v5l3 1M20 14a8 8 0 1 1-16 0 8 8 0 1 1 16 0',
  clock:'M22 12a10 10 0 1 1-20 0 10 10 0 0 1 20 0M12 6v6l4 2',
  level:'M21 12a9 9 0 1 1-18 0 9 9 0 0 1 18 0M12 1v6m0 10v6M1 12h6m10 0h6M16 9a2 2 0 1 1-4 0 2 2 0 1 1 4 0',
  counter:'M10 3 6 21M18 3l-4 18M3 9h18M2 15h18',
  gear:'m10 2-.7 2.5-2 .9L5 4.5 2.5 9l2 1.5v3L2.5 15 5 19.5l2.4-.9 2 .9L10 22h4l.7-2.5 2-.9 2.3.9 2.5-4.5-2-1.5v-3l2-1.5L19 4.5l-2.4.9-2-.9L14 2ZM15.5 12a3.5 3.5 0 1 1-7 0 3.5 3.5 0 1 1 7 0',
  sliders:'M3 6h4m4 0h10M3 18h10m4 0h4M11 6a2 2 0 1 1-4 0 2 2 0 1 1 4 0M17 18a2 2 0 1 1-4 0 2 2 0 1 1 4 0',
  wifi:'M2 8q10-9 20 0M5 12q7-6 14 0M8 16q4-4 8 0M12 20h.01',
  ble:'M5 6l13 12-6 4V2l6 4L5 18',
  phone:'M7 2h10q2 0 2 2v16q0 2-2 2H7q-2 0-2-2V4Q5 2 7 2M10 18h4',
  info:'M22 12a10 10 0 1 1-20 0 10 10 0 0 1 20 0M12 11v6m0-11v.5',
  power:'M12 2v10M7 5a9 9 0 1 0 10 0',
  sound:'M2 9h4l5-5v16l-5-5H2ZM15 8q4 4 0 8M18 5q7 7 0 14',
  mute:'M2 9h4l5-5v16l-5-5H2ZM16 9l6 6m-6 0 6-6',
  sun:'M17 12a5 5 0 1 1-10 0 5 5 0 0 1 10 0M12 1v2m0 18v2M1 12h2m18 0h2M4 4l1.5 1.5m13 13L20 20M4 20l1.5-1.5m13-13L20 4',
  cloud:'M6 19a5 5 0 0 1-1-10 7 7 0 0 1 13.5 1 4.5 4.5 0 0 1-.5 9Z',
  pin:'M12 22Q4 14 4 9a8 8 0 0 1 16 0Q20 14 12 22ZM15 9a3 3 0 1 1-6 0 3 3 0 1 1 6 0',
  drop:'M12 2Q5 11 5 15a7 7 0 0 0 14 0Q19 11 12 2Z',
  wind:'M2 8h11a3 3 0 1 0-3-3M2 12h17a3 3 0 1 0-3-3M4 16h9a3 3 0 1 1-3 3',
  plus:'M4 12h16M12 4v16',minus:'M4 12h16',
  camera:'M3 7h4l2-3h6l2 3h4q1 0 1 1v11q0 1-1 1H3q-1 0-1-1V8q0-1 1-1ZM16 13a4 4 0 1 1-8 0 4 4 0 1 1 8 0',
  movie:'M4 5h10q2 0 2 2v10q0 2-2 2H4q-2 0-2-2V7Q2 5 4 5ZM16 10l6-4v12l-6-4',
  photo:'M3 3h18v18H3ZM3 17l5-5 3 3 5-6 5 7M10 8a1.5 1.5 0 1 1-3 0 1.5 1.5 0 1 1 3 0',
  trash:'M3 6h18M9 6V3h6v3M5 6l1 15h12l1-15M10 10v7m4-7v7',
  bars:'M5 20v-6m7 6V5m7 15V9',
  key:'M3 5h18v14H3ZM7 10h.1m5 0h.1m5 0h.1M8 15h8',
  close:'M5 5l14 14m0-14L5 19',
};
function icon(id,size=24,color='currentColor'){
  return `<svg width="${size}" height="${size}" viewBox="0 0 24 24" fill="${id==='play'?color:'none'}" stroke="${color}" stroke-width="${id==='pause'?4:1.9}" stroke-linejoin="round" stroke-linecap="round" aria-hidden="true"><path d="${paths[id]}"/></svg>`;
}
const pad = v=>String(v).padStart(2,'0');
const clamp=(v,a,b)=>Math.max(a,Math.min(b,v));
const now=()=>performance.now();
const clock=()=>new Date().toTimeString().slice(0,5);
function duration(s,long=false){
  s=Math.max(0,Math.ceil(s));
  return (long||s>=3600?pad(Math.floor(s/3600))+':':'')+pad(Math.floor(s/60)%60)+':'+pad(s%60);
}
const escapeHTML=s=>String(s).replaceAll('&','&amp;').replaceAll('<','&lt;').replaceAll('>','&gt;').replaceAll('"','&quot;');
const place=(top,h,html,width=446,cls='',style='')=>`<div class="place ${cls}" style="top:${top}px;height:${h}px;left:${(466-width)/2}px;width:${width}px;${style}">${html}</div>`;
const badge=(name,c=blue)=>`<span class="badge" style="--c:${c}">${paths[name]?icon(name):name}</span>`;
const number=(value,unit='',size=42)=>`<span class="number" style="font-size:${size}px">${value}<em>${unit}</em></span>`;
const toggle=on=>`<i class="tgl ${on?'on':''}"></i>`;
const note=(title,sub='')=>place(157,144,`<div class="note">${title}<small>${sub}</small></div>`);
const ring=(percent,c,width=5)=>`<svg class="edge" width="466" height="466" viewBox="0 0 466 466"><g fill="none" stroke-width="${width}" transform="rotate(-90 233 233)"><circle cx="233" cy="233" r="${232-width/2}" stroke="#242424"/><circle class="progress" cx="233" cy="233" r="${232-width/2}" stroke="${c}" pathLength="100" stroke-linecap="round" stroke-dasharray="${percent} 100"/></g></svg>`;
const storageKey='toolbox.round.preview.1';
let saved={};
try{saved=JSON.parse(localStorage.getItem(storageKey))||{}}catch{}
function persist(k,v){saved[k]=v;try{localStorage.setItem(storageKey,JSON.stringify(saved))}catch{}}
let settings={wifi:true,ble:true,brightness:75,volume:50,face:0,home:60,off:10,sound:false,haptic:true,...saved.settings};
const saveSettings=()=>persist('settings',settings);
function feedback(sound=false){
  if(settings.haptic)navigator.vibrate?.(12);
  if((sound||settings.sound)&&settings.volume){
    try{
      const ac=feedback.audio??=new AudioContext(),osc=ac.createOscillator(),g=ac.createGain();
      osc.frequency.value=sound?780:460;
      g.gain.value=.0008*settings.volume;
      g.gain.exponentialRampToValueAtTime(.0001,ac.currentTime+(sound?.22:.05));
      osc.connect(g).connect(ac.destination);osc.start();osc.stop(ac.currentTime+.25);
    }catch{}
  }
}
// Each watch owns its navigation stack, button handlers and live clock.
class Watch {
  constructor(id,name,symbol,color,draw,state={}){
    Object.assign(this,{id,name,symbol,color,draw,s:state,page:'home',stack:[],scroll:0});
    this.el=document.createElement('article');
    this.el.dataset.id=id;
    this.el.setAttribute('aria-label',name);
    this.el.innerHTML='<div class="case"><div class="viewport"><div class="screen"></div></div></div><div class="keys"></div><div class="hint"></div><div class="sim"></div>';
    $('#gallery').append(this.el);
    this.screen=$('.screen',this.el);
    this.go=this.go.bind(this);this.back=this.back.bind(this);this.home=this.home.bind(this);
    this.paint=this.paint.bind(this);
  }
  position(){return $('.list',this.screen)?.scrollTop||0}
  go(p){this.stack.push([this.page,this.position()]);this.open(p)}
  open(p,scroll=0){this.page=p;this.paint(scroll)}
  back(){if(this.stack.length)this.open(...this.stack.pop());else this.drawer()}
  home(){this.stack=[];this.open('home')}
  drawer(){if(this.locked)return;if(this.s.update)this.s.update=null;this.go('drawer')}
  toast(text){
    clearTimeout(this.tt);$('.toast',this.screen)?.remove();
    const t=document.createElement('div');t.textContent=text;t.className='toast';this.screen.append(t);
    this.tt=setTimeout(()=>t.remove(),1400);
  }
  btn(label,fn,cls='',style='',attr=''){
    let i=this.actions.push(fn)-1;
    return `<button class="${cls}" style="${style}" data-btn="${i}" ${fn?'':'disabled'} ${attr}>${label}</button>`;
  }
  head(title,sub='',right=null,left=['back',this.back,'返回'],onTitle=null){
    const side=(a,r)=>a?this.btn(icon(a[0]),a[1],'round'+(r?' right':'')+(a[3]?' lit':''),'',`aria-label="${a[2]}" title="${a[2]}"`):'';
    const html=title+(onTitle?' '+icon('down',15):'')+(sub?'<small'+(sub.length>12&&!sub.includes('<')?' class="wide"':'')+'>'+sub+'</small>':'');
    const cls='title'+(title.length>5||onTitle?' long':'');
    return '<div class="head">'+side(left,false)+(onTitle?this.btn(html,onTitle,cls):'<div class="'+cls+'">'+html+'</div>')+side(right,true)+'</div>';
  }
  foot(...actions){
    return '<div class="foot">'+actions.map(([text,fn,symbol,lit],i)=>this.btn((symbol?icon(symbol,20):'')+text,fn,((lit??i===actions.length-1)?'lit':''))).join('')+'</div>';
  }
  tabs(labels,index,fn){
    return '<div class="tabs">'+labels.map((s,i)=>this.btn(s,()=>fn(i),i===index?'on':'')).join('')+'</div>';
  }
  // Three centered rows at rest. Recalculate the chord width as each row moves.
  list(items,top=97,pitch=100,visible=3){
    let h=pitch*visible-10,offset=top+Math.max(0,(visible-items.length)*pitch/2);
    const rows=items.map(([symbol,title,sub,fn,value,c],i)=>{
      let html=(symbol?badge(symbol,c||colors[i%8]):'')+'<span class="copy">'+title+(sub?'<small>'+sub+'</small>':'')+'</span><span class="end">'+(value??(fn?icon('next',22):''))+'</span>';
      return fn?this.btn(html,fn,'row','height:'+(pitch-10)+'px'):'<div class="row" style="height:'+(pitch-10)+'px">'+html+'</div>';
    }).join('');
    return `<div class="list" data-pitch="${pitch}" style="top:${offset}px;height:${Math.min(h,items.length*pitch-10)}px">${rows}</div>`+(items.length>visible?'<svg width="466" height="466" class="arc"><path d="M420 97 A231 231 0 0 1 404 388" stroke="#383838" stroke-width="3" fill="none"/><path class="thumb" d="M420 97 A231 231 0 0 1 404 388" stroke="#b3b3b3" stroke-width="3" fill="none" pathLength="100"/></svg>':'');
  }
  layoutList(){
    let l=$('.list',this.screen);if(!l)return;
    let pitch=+l.dataset.pitch;
    const update=()=>{
      const middle=l.offsetTop-l.scrollTop+pitch/2-5;
      Array.from(l.children).forEach((r,i)=>{
        const dy=middle+i*pitch-233;
        const radius=223-(pitch-10)/2;
        r.style.width=(2*Math.sqrt(Math.max(0,radius**2-dy**2))+pitch-10)+'px';
      });
      const thumb=$('.thumb',this.screen);
      if(thumb){thumb.setAttribute('stroke-dasharray',100*l.clientHeight/l.scrollHeight+' 110');thumb.setAttribute('stroke-dashoffset',-l.scrollTop*100/l.scrollHeight)}
    };
    l.onscroll=update;update();
  }
  slider(label,v,min,max,unit,c,set,style='',show=n=>n,step=1,symbol=''){
    const i=this.sliders.push({min,max,v,step,set,show})-1;
    return this.btn((symbol?icon(symbol):'')+label+'<span class="number"><b>'+show(v)+'</b><em>'+unit+'</em></span>',()=>this.adjust(label,i,unit,c),'slider',`--c:${c};--pct:${100*(v-min)/(max-min)}%;${style}`,`data-slider="${i}"`);
  }
  adjust(label,i,unit,c){
    if(this.page==='fine')return;this.edit={label,unit,c,...this.sliders[i]};
    this.go('fine');
  }
  confirm(title,desc,detail,action,ok='确认',key='B'){
    this.ask={title,desc,detail,action,ok,key};this.go('confirm');
  }
  keys(a,b,hint='',holdA=null,holdB=null){
    this.keyActions={A:a,B:b,holdA,holdB};this.hint=hint;
  }
  paint(scroll=this.position()){
    this.actions=[];this.sliders=[];this.tick=this.swipe=this.gesture=this.vertical=this.wheel=null;
    this.sim='';this.locked=false;
    this.keys(['返回',this.back],null);
    const markup=commonPage(this)??this.draw(this);
    this.screen.classList.toggle('shown',this.screen.dataset.page===this.page);
    this.screen.innerHTML=markup;
    if(!this.locked&&this.page!=='control'&&!(this.id==='level'&&this.page==='home'))this.screen.insertAdjacentHTML('beforeend','<button class="grab" aria-label="下拉状态栏" title="下拉看时间，再次下拉打开控制中心"><i></i></button>');
    this.screen.dataset.page=this.page;
    const list=$('.list',this.screen);if(list)list.scrollTop=scroll;
    this.layoutList();
    const keys=$('.keys',this.el);
    const controls=['A','B'].map(k=>{
      const item=this.keyActions[k];
      return `<button data-key="${k}" aria-label="${k} ${item?.[0]||'无操作'}" ${item?.[1]||this.keyActions['hold'+k]?'':'aria-disabled="true"'}><b>${k}</b>${item?.[0]||'—'}</button>`;
    }).join('')+'<button class="expand" title="放大'+this.name+'" aria-label="放大'+this.name+'">'+icon('expand',17)+'</button>';
    if(keys.innerHTML!==controls)keys.innerHTML=controls;
    $('.hint',this.el).textContent=this.hint;
    $('.sim',this.el).innerHTML=this.sim;
    if(this.page==='custom')mountTimePicker(this);
    this.tick?.();
  }
}
function commonPage(w){
  const {page,back}=w;
  if(page==='confirm'){
    const {title,desc,detail,action,ok,key}=w.ask;
    w.keys(key==='A'?[ok,action]:['取消',back],key==='B'?[ok,action]:null);
    return w.head(title)+note(desc,detail)+w.foot(['取消',back],[ok,action]);
  }
  if(page==='fine'){
    const e=w.edit;
    const change=v=>{e.v=clamp(v,e.min,e.max);w.paint()};
    const done=()=>{e.set(e.v);back();if(w.id==='settings'||w.page==='control'||w.stack.some(([p])=>p==='prefs'))syncSettings(w)};
    w.keys(['取消',back],['确定',done]);
    return w.head(e.label,'横拖调节')+place(144,132,w.slider(e.label,e.v,e.min,e.max,e.unit,e.c,v=>e.v=v,'width:100%;height:100%',e.show,e.step))+
      place(294,70,w.btn(icon('minus'),()=>change(e.v-e.step),'pill')+w.btn(icon('plus'),()=>change(e.v+e.step),'pill'),312,'pair')+w.foot(['取消',back],['确定',done]);
  }
  if(page==='drawer'){
    let index=w.drawerIndex??watches.indexOf(w);
    const move=d=>{w.drawerIndex=(index+d+watches.length)%watches.length;w.paint()};
    const app=watches[index];
    const open=()=>{back();choose(app,true)};
    w.keys(['上一个',()=>move(-1)],['下一个',()=>move(1)],'横滑切换应用，点按图标进入');
    w.swipe=d=>move(d);
    return w.head('应用',pad(index+1)+' / '+pad(watches.length))+place(113,245,w.btn(icon('back',38),()=>move(-1))+w.btn(icon(app.symbol,80,app.color)+app.name,open,'tile','width:226px;height:222px;gap:16px;font-size:27px')+w.btn(icon('next',38),()=>move(1)),412,'','justify-content:space-between');
  }
  if(page==='control'){
    const settingsPage=()=>{
      if(w.stack.at(-1)?.[0]==='home'&&w.id==='settings')back();
      else w.open('prefs');
    };
    w.keys(['返回',back],null,'上划关闭控制中心，返回原页面。');
    return controlPanel(w,settingsPage);
  }
  if(page==='keyboard')return keyboardPage(w);
  if(page==='prefs'||w.stack.some(([p])=>p==='prefs'))return setup(w);
}
// Mirror the LVGL battery geometry and keep the 16 px bolt slot reserved.
const power={percent:82,external:false};
// Original 16 × 20 A8 charging mark from main/system/ui.cpp.
const boltMask=[
  0,0,0,0,0,0,0,0,0,0,18,1,0,0,0,0,
  0,0,0,0,0,0,0,0,0,33,232,49,0,0,0,0,
  0,0,0,0,0,0,0,0,14,210,250,9,0,0,0,0,
  0,0,0,0,0,0,0,5,187,255,205,0,0,0,0,0,
  0,0,0,0,0,0,0,152,255,255,153,0,0,0,0,0,
  0,0,0,0,0,0,123,255,255,255,100,0,0,0,0,0,
  0,0,0,0,0,85,253,255,255,255,47,0,0,0,0,0,
  0,0,0,0,58,247,255,255,255,255,124,119,119,119,96,0,
  0,0,0,35,234,255,255,255,255,255,255,255,255,255,164,0,
  0,0,18,216,255,255,255,255,255,255,255,255,255,202,10,0,
  0,5,188,255,255,255,255,255,255,255,255,255,222,22,0,0,
  0,152,255,255,255,255,255,255,255,255,255,237,39,0,0,0,
  0,86,119,119,119,121,253,255,255,255,249,63,0,0,0,0,
  0,0,0,0,0,41,255,255,255,254,94,0,0,0,0,0,
  0,0,0,0,0,95,255,255,255,127,0,0,0,0,0,0,
  0,0,0,0,0,148,255,255,167,1,0,0,0,0,0,0,
  0,0,0,0,0,202,255,194,7,0,0,0,0,0,0,0,
  0,0,0,0,6,248,220,20,0,0,0,0,0,0,0,0,
  0,0,0,0,45,234,35,0,0,0,0,0,0,0,0,0,
  0,0,0,0,1,17,0,0,0,0,0,0,0,0,0,0
];
const chargeBolt=boltMask.map((a,i)=>a?'<rect x="'+i%16+'" y="'+(4+Math.floor(i/16))+'" width="1" height="1" fill="#afe4ca" opacity="'+a/255+'"/>':'').join('');
function battery(percent=power.percent,device=true,shade='currentColor'){
  const offset=device?16:0;
  const bolt=device&&power.external?chargeBolt:'';
  return `<svg class="battery" width="${28+offset}" height="28" viewBox="0 0 ${28+offset} 28" aria-hidden="true">${bolt}
    <g transform="translate(${offset} 0)" fill="${shade}">
      <rect x="3" y="8" width="18" height="12" rx="1.5" fill="none" stroke="${shade}" stroke-width="2"/>
      <rect x="23" y="11" width="2" height="6" rx="1"/>
      <rect x="5" y="10" width="${Math.floor(14*clamp(percent,0,100)/100)}" height="8" rx="1"/>
    </g></svg>`;
}
function controlPanel(w,openSettings){
  const wifi=w.btn(icon('wifi',30,settings.wifi?blue:'currentColor')+'Wi-Fi '+toggle(settings.wifi),()=>switchSetting(w,'wifi'),'pill wireless');
  return '<div class="control-sheet">'+place(34,48,clock(),244,'number','font-size:34px')+
    place(95,78,wifi,359)+systemSliders(w,183)+
    place(370,58,battery()+power.percent+'%'+w.btn(icon('gear',27),openSettings,'round-settings','','aria-label="设置"'),285,'battery-row')+'</div>';
}
