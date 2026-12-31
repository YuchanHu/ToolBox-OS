'use strict';
const watches=[
  new Watch('stopwatch','秒表','timer',blue,stopwatch,{value:158540,start:null,laps:[51420,103180,154320]}),
  new Watch('weather','天气','cloud',gold,weather,{city:saved.city??0,updated:saved.updated||'09:41',day:0}),
  new Watch('level','水平仪','level',teal,level,{bias:saved.bias||[0,0],xy:[1.41,-1.88],zero:[0,0],tol:saved.tol||.1,sound:saved.tone||false}),
  new Watch('timer','倒计时','clock',gold,countdown,{usual:saved.usual||600}),
  new Watch('counter','计数器','counter',purple,counter,{n:saved.count??128}),
  new Watch('camera','相机遥控','camera',cyan,camera,cameraState()),
  new Watch('settings','设置','gear',blue,setup)
];
const timerWatch=watches.find(w=>w.id==='timer');
configureCountdown(timerWatch,timerWatch.s.usual);
let active=watches[0];
const solo=()=>document.body.classList.contains('solo');
function choose(w,one=solo()){
  const switchMode=one!==solo();
  active=w;document.body.classList.toggle('solo',one);
  watches.forEach(a=>a.el.classList.toggle('current',a===w));
  $$('nav button').forEach((btn,i)=>btn.classList.toggle('on',watches[i]===w));
  $('#all').classList.toggle('on',!one);$('#single').classList.toggle('on',one);
  if(one){
    const nav=$('nav'),tab=$('nav .on');
    if(nav.scrollWidth>nav.clientWidth)nav.scrollLeft=tab.offsetLeft+(tab.offsetWidth-nav.clientWidth)/2;
    w.layoutList();
  }
  if(switchMode)window.scrollTo(0,0);
  if(!one&&switchMode)w.el.scrollIntoView({block:'nearest'});
}
const sizeObserver=new ResizeObserver(entries=>{
  for(const e of entries)if(e.contentRect.width)$('.screen',e.target).style.transform='scale('+e.contentRect.width/466+')';
});
function timeCard(w){
  const card=document.createElement('div');
  card.className='pull';
  card.innerHTML=clock()+'<small>'+battery()+' '+power.percent+'%</small>';
  w.screen.append(card);
  if(w.page==='keyboard')w.keyboard.value=$('.field',w.screen).value;
  return card;
}
function slidePanel(panel,from,to,velocity=0,remove=false){
  panel.getAnimations().forEach(anim=>anim.cancel());
  const remaining=Math.abs(to-from);
  const duration=velocity?clamp(remaining/Math.abs(velocity),Math.min(remaining*2,120),200):clamp(2*remaining,80,200);
  const frames=[from,to].map(y=>({transform:'translateY('+y+'px)'}));
  panel.style.transform=frames[1].transform;
  const animation=panel.animate(frames,{duration,easing:'ease-out'});
  if(remove)animation.onfinish=()=>panel.remove();
}
function expireCard(w,card){
  clearTimeout(w.pullTimeout);
  w.pullTimeout=setTimeout(()=>{
    card.classList.add('leaving');
    slidePanel(card,0,-card.offsetHeight,0,true);
  },1500);
}
function showStatus(w){
  if(w.page==='control'||w.locked)return;
  clearTimeout(w.pullTimeout);
  if($('.pull:not(.leaving)',w.screen)){
    w.go('control');
    slidePanel($('.control-sheet',w.screen),-466,0);
  }else{
    const panel=timeCard(w);slidePanel(panel,-panel.offsetHeight,0);expireCard(w,panel);
  }
}
// Move a single sheet with the finger. Keep live app state untouched during a partial drag.
function beginPull(w,d,closing){
  const card=$('.pull:not(.leaving)',w.screen);
  clearTimeout(w.pullTimeout);
  const full=closing?w.page==='control':!!card;
  let panel;
  if(!full)panel=card||timeCard(w);
  else if(closing)panel=$('.control-sheet',w.screen);
  else{
    const preview=Object.create(w);
    preview.actions=[];preview.sliders=[];
    card.remove();
    w.screen.insertAdjacentHTML('beforeend',controlPanel(preview,()=>{}));
    panel=$('.control-sheet',w.screen);
  }
  panel.getAnimations().forEach(anim=>anim.cancel());
  Object.assign(d,{kind:'pull',panel,closing,full,height:full?466:panel.offsetHeight});
}
function endPull(w,d,cancel){
  const {panel,closing,full,height,offset}=d;
  const speed=now()-d.sampleTime<100?d.velocity:0;
  const accepted=!cancel&&(closing?-speed>.30||-offset>height/2:speed>.30||offset>-height/2);
  if(full&&accepted){
    if(closing){
      w.back();
      panel.inert=true;
      w.screen.append(panel);
      slidePanel(panel,offset,-height,speed,true);
    }else{
      w.go('control');slidePanel($('.control-sheet',w.screen),offset,0,speed);
    }
    return;
  }
  const hide=closing?accepted:!accepted;
  if(hide)panel.classList.add('leaving');
  if(!full&&!hide)expireCard(w,panel);
  if(full&&hide)expireCard(w,timeCard(w));
  slidePanel(panel,offset,hide?-height:0,speed,hide);
}
function fireKey(w,k,hold){
  const fn=hold?w.keyActions['hold'+k]:w.keyActions[k]?.[1];
  if(fn){if(!w.locked&&!w.s.movie)feedback();fn()}
}
const depressed=new Map();
function down(w,k){
  if(depressed.has(k))return;
  const b=$('[data-key="'+k+'"]',w.el);
  b.classList.add('down');depressed.set(k,{w,b,time:now()});
  if(depressed.size===2&&depressed.get('A').w===depressed.get('B').w){
    for(const p of depressed.values())p.chord=true;
  }
}
function up(k,cancel=false){
  const p=depressed.get(k);if(!p)return;
  depressed.delete(k);p.b.classList.remove('down');
  if(cancel)return;
  if(p.chord){
    if(depressed.size&&now()-Math.max(p.time,[...depressed.values()][0].time)>=600&&p.w.page!=='drawer')p.w.drawer();
    return;
  }
  fireKey(p.w,k,now()-p.time>=600&&!!p.w.keyActions['hold'+k]);
}
function bind(w){
  const el=w.el,screen=w.screen;
  let drag=null,suppress=0;
  const point=e=>{const r=screen.getBoundingClientRect();return [(e.clientX-r.left)*466/r.width,(e.clientY-r.top)*466/r.height]};
  el.addEventListener('pointerdown',e=>{
    choose(w);
    const key=e.target.closest('[data-key]');if(key){key.setPointerCapture(e.pointerId);down(w,key.dataset.key)}
  });
  for(const event of ['pointerup','pointercancel'])el.addEventListener(event,e=>{
    const key=e.target.closest('[data-key]');if(key)up(key.dataset.key,event==='pointercancel');
  });
  screen.addEventListener('pointerdown',e=>{
    if(w.locked||e.target.tagName==='INPUT'||!e.isPrimary||e.target.closest('.roller'))return;
    suppress=0;
    const [x,y]=point(e),slider=e.target.closest('[data-slider]'),list=e.target.closest('.list');
    drag={x,y,sampleTime:now(),lastY:y,slider,list,scroll:list?.scrollTop,tilt:e.target.closest('[data-tilt]'),wheel:e.target.closest('[data-dial]'),kind:''};
    if(drag.wheel)drag.angle=Math.atan2(y-233,x-233);
    if(e.target.tagName!=='INPUT')e.target.setPointerCapture?.(e.pointerId);
  });
  screen.addEventListener('pointermove',e=>{
    if(!drag||!e.isPrimary||w.locked)return;
    const [x,y]=point(e),dx=x-drag.x,dy=y-drag.y;
    if(!drag.kind){
      if(Math.hypot(dx,dy)<9)return;
      const card=$('.pull:not(.leaving)',screen);
      if(w.page!=='control'&&(drag.y<64||card)&&dy>Math.abs(dx))beginPull(w,drag,false);
      else if((card||w.page==='control')&&-dy>Math.abs(dx)){
        if(w.page==='control'&&-dy<35)return;
        beginPull(w,drag,true);
      }
      else if(drag.tilt&&w.gesture)drag.kind='tilt';
      else if(drag.wheel&&w.dial)drag.kind='dial';
      else if(Math.abs(dx)>Math.abs(dy))drag.kind=drag.slider?'slide':'swipe';
      else if(drag.list)drag.kind='scroll';
      else drag.kind='vertical';
      screen.setPointerCapture(e.pointerId);
    }
    if(drag.kind==='pull'){
      const t=now();
      drag.velocity=(y-drag.lastY)/Math.max(1,t-drag.sampleTime);
      drag.lastY=y;drag.sampleTime=t;
      drag.offset=clamp(dy-(drag.closing?0:drag.height),-drag.height,0);
      drag.panel.style.transform='translateY('+drag.offset+'px)';
    }else if(drag.kind==='slide'){
      const bar=drag.slider,r=bar.getBoundingClientRect(),a=w.sliders[bar.dataset.slider];
      const v=clamp(a.min+Math.round((e.clientX-r.left)/r.width*(a.max-a.min)/a.step)*a.step,a.min,a.max);
      bar.style.setProperty('--pct',100*(v-a.min)/(a.max-a.min)+'%');$('b',bar).textContent=a.show(v);drag.value=v;
    }else if(drag.kind==='scroll'){
      drag.list.style.scrollSnapType='none';drag.list.scrollTop=drag.scroll-dy;
    }else if(drag.kind==='tilt')w.gesture?.(x,y);
    else if(drag.kind==='dial'){
      const angle=Math.atan2(y-233,x-233);
      const steps=Math.trunc(Math.atan2(Math.sin(angle-drag.angle),Math.cos(angle-drag.angle))*12/Math.PI);
      if(steps){drag.angle+=steps*Math.PI/12;w.dial(steps)}
    }else if(drag.kind==='vertical'&&w.id==='weather'&&w.page==='home'&&dy>55&&!$('.toast',screen))w.toast('松开刷新');
  });
  function finish(e){
    if(!drag||!e.isPrimary)return;
    const d=drag;drag=null;
    if(!d.kind)return;
    suppress=now()+350;
    const [x,y]=point(e),dx=x-d.x,dy=y-d.y;
    if(d.kind==='pull'){endPull(w,d,e.type==='pointercancel');return}
    if(d.kind==='scroll'){d.list.style.scrollSnapType='';return}
    if(e.type==='pointercancel'){w.paint();return}
    if(d.kind==='slide'&&d.value!==undefined){
      const a=w.sliders[d.slider.dataset.slider];a.set(d.value);feedback();
      if(w.page==='control'||w.id==='settings'||w.stack.some(([p])=>p==='prefs'))syncSettings(w);else w.paint();
    }
    if(d.kind==='vertical'){
      if(w.id==='weather'&&w.page==='home'&&dy>55)w.refresh();
      else if(w.wheel&&Math.abs(dy)>23)w.wheel(-Math.round(dy/48));
      else if(w.vertical&&Math.abs(dy)>40)w.vertical(dy<0?1:-1);
    }
    if(d.kind==='swipe'&&Math.abs(dx)>42)w.swipe?.(dx<0?1:-1,d.y,dx);
  }
  screen.addEventListener('pointerup',finish);
  screen.addEventListener('pointercancel',finish);
  screen.addEventListener('wheel',e=>{
    if(w.locked){e.preventDefault();return}
    if(w.wheel||w.vertical){e.preventDefault();(w.wheel||w.vertical)(Math.sign(e.deltaY))}
  },{passive:false});
  el.addEventListener('click',e=>{
    if(e.target.closest('[data-tilt]')&&now()>=suppress){
      const tools=$('.level-tools',screen);
      tools.classList.add('visible');
      clearTimeout(w.toolsTimeout);
      w.toolsTimeout=setTimeout(()=>tools.classList.remove('visible'),2000);
      return;
    }
    const btn=e.target.closest('button');if(!btn||btn.disabled)return;
    if(btn.classList.contains('expand'))return choose(w,true);
    if(btn.classList.contains('grab')&&now()>=suppress)return showStatus(w);
    if(btn.dataset.key){if(e.detail===0)fireKey(w,btn.dataset.key,false);return}
    if(w.locked||now()<suppress)return;
    if(!w.s.movie)feedback();
    w.actions[btn.dataset.btn]?.();
  });
}
$('#all').insertAdjacentHTML('afterbegin',icon('grid',17));
$('#single').insertAdjacentHTML('afterbegin',icon('solo',18));
$('#all').onclick=()=>choose(active,false);$('#single').onclick=()=>choose(active,true);
$('#help').innerHTML=icon('help',23);$('#help').onclick=()=>$('dialog').showModal();
$('#external').onchange=e=>{
  power.external=e.target.checked;
  for(const w of watches){
    if(w.page==='control'||(w.id==='camera'&&w.page!=='keyboard'))w.paint();
    const row=$('.pull small',w.screen);
    if(row)row.innerHTML=battery()+' '+power.percent+'%';
  }
};
$('#reset').onclick=()=>{try{localStorage.removeItem(storageKey)}catch{}location.reload()};
watches.forEach(w=>{
  const b=document.createElement('button');b.innerHTML=icon(w.symbol,21,w.color)+w.name;
  b.onclick=()=>choose(w,true);$('nav').append(b);
  bind(w);sizeObserver.observe($('.viewport',w.el));w.paint();
});
const initial=watches.find(w=>w.id===location.hash.slice(1));
choose(initial||active,!!initial);
if(location.hash==='#control'){choose(watches.at(-1),true);active.go('control')}
window.addEventListener('keydown',e=>{
  if(e.repeat||e.metaKey||e.ctrlKey||e.altKey||$('dialog').open)return;
  if(e.target.tagName==='INPUT'){
    if(!e.isComposing&&e.key==='Enter')fireKey(active,'B',false);
    if(e.key==='Escape')active.back();return;
  }
  const k=e.key.toUpperCase();
  if(['A','B'].includes(k)){e.preventDefault();down(active,k)}
  if(e.key==='Escape')choose(active,false);
  if(solo()&&['ArrowLeft','ArrowRight'].includes(e.key))choose(watches[(watches.indexOf(active)+(e.key==='ArrowLeft'?watches.length-1:1))%watches.length],true);
});
window.addEventListener('keyup',e=>up(e.key.toUpperCase()));
window.addEventListener('blur',()=>{up('A',true);up('B',true)});
setInterval(()=>{
  for(const w of watches){
    if(w.draw===countdown)timerTick(w);
    if(w.id==='camera')cameraTick(w);
    if(w.el.offsetWidth)w.tick?.();
  }
},32);
