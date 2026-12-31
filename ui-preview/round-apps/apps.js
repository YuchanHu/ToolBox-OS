'use strict';
const nf=(v,n=2)=>v.toFixed(n);
const splitTime=t=>duration(Math.floor(t/1000))+'.'+pad(Math.floor(t/10)%100);
function stopwatch(w){
  const {s,back,go}=w;
  const elapsed=()=>s.value+(s.start==null?0:now()-s.start);
  const running=s.start!=null;
  const toggleTime=()=>{s.value=elapsed();s.start=running?null:now();w.paint()};
  const lap=()=>{if(running)s.laps.push(elapsed());else{s.value=0;s.laps=[]}w.paint(0)};
  const lines=s.laps.map((t,i)=>[pad(i+1),'第 '+(i+1)+' 圈','分段 '+splitTime(t-(s.laps[i-1]||0)),null,'<strong>'+splitTime(t)+'</strong>',colors[i%3]]).reverse();
  if(w.page==='laps'){
    return w.head('计圈记录',s.laps.length+' 圈')+(lines.length?w.list(lines):note('还没有记录','计时中按 A 计圈'));
  }
  const records=()=>go('laps');
  const a=[running?'计圈':'复位',running||s.value?lap:null,running?'flag':'reset'];
  const b=[running?'暂停':s.value?'继续':'开始',toggleTime,running?'pause':'play'];
  w.keys(a,b,'计时中按 A 计圈，暂停后按 A 复位。点右上角查看全部记录。');
  w.tick=()=>{
    const t=elapsed(),v=splitTime(t),big=$('.elapsed',w.screen);
    big.textContent=v.slice(0,-3);big.style.fontSize=(t>=3600000?66:99)+'px';
    $('.hundredths',w.screen).textContent=v.slice(-3);
    $('.progress',w.screen).setAttribute('stroke-dasharray',t%60000/600+' 100');
  };
  const latest=lines.slice(0,2).map(([n,title,sub,_,time,c],i)=>place(225+i*77,67,
    w.btn(badge(n,c)+'<span class="copy">'+title+'</span><span class="end">'+time+'</span>',records,'row','width:100%;height:100%;margin:0'),i?363:431)).join('');
  return w.head('秒表',running?'计时中':s.value?'已暂停':'准备就绪',['list',records,'计圈记录'],['grid',w.drawer.bind(w),'应用列表'])+
    place(lines.length?99:152,118,'<span class="number"><span class="elapsed"></span><span class="hundredths" style="font-size:54px;color:'+blue+'"></span></span>')+
    (latest||place(287,42,'按 B 开始计时',280,'sub'))+w.foot(a,b)+ring(elapsed()%60000/600,blue,5);
}
function counter(w){
  const {s,home}=w;
  const change=d=>{s.n=clamp(s.n+d,0,2147483647);persist('count',s.n);w.paint()};
  const reset=()=>w.confirm('重置计数','确定清空 '+s.n+' 次计数？','清空后无法恢复',()=>{s.n=0;persist('count',0);home()},'确定重置','touch');
  let a=['减一',()=>change(-1),'minus'],b=['加一',()=>change(1),'plus'];
  w.keys(a,b,'轻触数字加一，按 A 减一。长按 A 请求重置，点屏幕确认。计数自动保存在本机。',reset);
  return w.head('计数器','自动保存',['reset',reset,'重置计数'],['grid',w.drawer.bind(w),'应用列表'])+
    place(128,210,w.btn(number(s.n,'',Math.min(150,659/String(s.n).length)),b[1],'counter-number','','aria-label="计数加一"'),440);
}
function configureCountdown(w,seconds){
  Object.assign(w.s,{total:seconds,remain:seconds,until:0,ended:false});
}
function timerTick(w){
  const s=w.s;
  if(!s.until||now()<s.until)return;
  Object.assign(s,{remain:0,until:0,ended:true});
  feedback(true);w.paint();w.toast('时间到');
}
const leftSeconds=s=>s.until?Math.max(0,(s.until-now())/1000):s.remain;
function countdown(w){
  const {s,go,back,page}=w;
  const use=seconds=>{configureCountdown(w,seconds);w.stack=[['home',0]];w.open('time')};
  const reset=()=>{configureCountdown(w,s.total);w.paint()};
  const start=()=>{
    if(s.until){s.remain=leftSeconds(s);s.until=0}
    else {if(s.ended)configureCountdown(w,s.total);s.until=now()+s.remain*1000}
    w.paint();
  };
  if(page==='home'){
    const usual=()=>use(s.usual);
    const custom=()=>{s.draft=[Math.floor(s.usual/3600),Math.floor(s.usual/60)%60,s.usual%60];go('custom')};
    w.keys(['自定义',custom],['开始',()=>{usual();start()}],'选择预设进入计时页，按 B 直接开始常用时长。');
    return w.head('倒计时','常用 '+duration(s.usual),null,['grid',w.drawer.bind(w),'应用列表'])+
      [0,1,2].map(i=>place(97+100*i,90,[0,1].map(j=>{
        const n=[1,3,5,10,15,30][2*i+j],c=[blue,purple,teal,gold,pink,cyan][2*i+j];
        return w.btn('<b>'+n+'<span>分钟</span></b>',()=>use(n*60),'tile','--c:'+c);
      }).join(''),[394,446,374][i],'pair')).join('')+
      w.foot(['常用时长',usual],['自定义',custom]);
  }
  if(page==='custom'){
    const seconds=()=>s.draft[0]*3600+s.draft[1]*60+s.draft[2];
    const apply=()=>seconds()?use(seconds()):w.toast('时长不能为零');
    const storeTime=()=>{
      if(!seconds())return w.toast('时长不能为零');
      s.usual=seconds();persist('usual',s.usual);w.toast('已保存 '+duration(s.usual,true));
    };
    w.keys(['取消',back],['使用',apply],'上下拖动各列或滚动鼠标滚轮，点按相邻数字微调。');
    const columns=['时','分','秒'].map((label,i)=>
      '<div class="roller" data-roller="'+i+'" tabindex="0" role="spinbutton" aria-label="'+label+'" aria-valuemin="0" aria-valuemax="'+(i?59:99)+'">'+
      '<div class="digits">'+'<b></b>'.repeat(7)+'</div><span>'+label+'</span></div>').join('');
    return w.head('自定义时间')+place(94,296,columns,392,'picker')+w.foot(['保存常用',storeTime],['使用',apply]);
  }
  const run=!!s.until;
  const status=s.ended?'时间到':run?'计时中':s.remain===s.total?'准备就绪':'已暂停';
  const action=[run?'暂停':s.ended?'再来一次':s.remain<s.total?'继续':'开始',start,run?'pause':'play'];
  const options=['重置',reset,'reset'];
  w.keys(options,action,'按 A 恢复设定时长，按 B 启动或暂停。');
  if(run)w.sim=w.btn('跳至最后 3 秒',()=>{s.until=Math.min(s.until,now()+3000)});
  w.tick=()=>{
    const left=leftSeconds(s);
    $('.remaining',w.screen).textContent=duration(left,s.total>=3600);
    $('.progress',w.screen).setAttribute('stroke-dasharray',100*left/s.total+' 100');
  };
  return w.head(w.name,status,null,['back',()=>{reset();back()},'选择时长'])+
    place(107,60,icon('timer',54,gold))+
    place(169,115,'<span class="remaining number '+(s.ended?'alarm':'')+'" style="font-size:'+(s.total>=3600?72:104)+'px"></span>')+
    place(298,59,'设定时长　'+duration(s.total),296,'pill')+w.foot(options,action)+ring(100,gold,6);
}

// Each column moves independently. Keep an unwrapped position so 59 → 00 is a single step.
function mountTimePicker(w){
  $$('.roller',w.screen).forEach((column,i)=>{
    const digits=$$('b',column),count=i?60:100,pitch=64;
    const wrap=n=>((n%count)+count)%count;
    let pos=w.s.draft[i],target=pos,frame,drag;
    function render(next){
      pos=next;
      const center=Math.round(pos);
      digits.forEach((node,j)=>{
        const delta=center+j-3-pos,d=Math.abs(delta);
        const y=128*Math.sin(clamp(delta*.52,-1.57,1.57));
        node.textContent=pad(wrap(center+j-3));
        node.style.transform='translateY('+y+'px) scale('+(1-.10*d)+','+Math.max(.30,Math.cos(delta*.45))+')';
        node.style.opacity=clamp(1-d*.40,0,1);
      });
      column.setAttribute('aria-valuenow',wrap(center));
    }
    function settle(value){
      cancelAnimationFrame(frame);
      target=Math.round(value);w.s.draft[i]=wrap(target);
      const start=now(),from=pos;
      const draw=()=>{
        if(!column.isConnected)return;
        const t=clamp((now()-start)/185,0,1);
        render(from+(target-from)*(1-(1-t)**3));
        if(t<1)frame=requestAnimationFrame(draw);
      };
      draw();
    }
    const y=e=>(e.clientY-column.getBoundingClientRect().top)*296/column.getBoundingClientRect().height-148;
    column.onpointerdown=e=>{
      if(!e.isPrimary)return;
      cancelAnimationFrame(frame);column.setPointerCapture(e.pointerId);
      drag={base:pos,y:y(e),last:y(e),time:now(),velocity:0};
    };
    column.onpointermove=e=>{
      if(!drag||!e.isPrimary)return;
      const cur=y(e),t=now();
      drag.velocity=(drag.last-cur)/Math.max(t-drag.time,8);
      drag.time=t;drag.last=cur;
      render(drag.base+(drag.y-cur)/pitch);
    };
    column.onpointerup=e=>{
      if(!drag||!e.isPrimary)return;
      const cur=y(e),flick=now()-drag.time<75?clamp(drag.velocity*.45,-4,4):0;
      settle(Math.abs(cur-drag.y)<6?drag.base+Math.round(cur/pitch):pos+flick);
      drag=null;feedback();
    };
    column.onpointercancel=()=>{drag=null;settle(target)};
    column.onwheel=e=>{
      e.preventDefault();e.stopPropagation();
      if(!drag&&e.deltaY)settle(target+Math.sign(e.deltaY));
    };
    column.onkeydown=e=>{
      if(e.key==='ArrowUp'||e.key==='ArrowDown'){
        e.preventDefault();e.stopPropagation();settle(target+(e.key==='ArrowUp'?-1:1));
      }
    };
    render(pos);
  });
}
function level(w){
  const {s,page,back,go}=w;
  const [dx,dy]=s.xy.map((v,i)=>v-s.bias[i]-(s.pin||s.zero)[i]);
  const error=Math.hypot(dx,dy);
  const sound=()=>{s.sound=!s.sound;persist('tone',s.sound);w.paint();if(s.sound)feedback(true)};
  const zero=()=>{s.zero=s.xy.map((v,i)=>v-s.bias[i]);s.pin=null;w.paint();w.toast('相对零点已设置')};
  const pin=()=>{s.pin=s.pin?null:s.xy.map((v,i)=>v-s.bias[i]);w.paint();w.toast(s.pin?'已锁定目标方向':'已退出 PIN')};
  const freeze=()=>{s.frozen=!s.frozen;w.paint()};
  if(page==='options'){
    return w.head('水平仪设置','测量与校准')+w.list([
      ['sound','提示音','接近目标时提醒',sound,toggle(s.sound)],
      ['level','容差','点按切换精度',()=>{s.tol=[.1,.2,.5,.05][[.05,.1,.2,.5].indexOf(s.tol)];persist('tol',s.tol);w.paint()},nf(s.tol)+'°'],
      ['reset','清除相对零点','保留基础校准',()=>{s.zero=[0,0];w.toast('相对零点已清除')}],
      ['level','相对置零','以当前方向为零点',()=>{back();zero()}],
      ['pin',s.pin?'退出 PIN':'锁定 PIN','以当前方向为目标',()=>{back();pin()}],
      ['sliders','翻转校准','原地旋转 180°',()=>{s.first=null;go('calibrate')}]
    ]);
  }
  if(page==='calibrate'){
    const collect=()=>{
      if(s.calibrating)return;
      s.frozen=false;s.calibrating=true;w.paint();
      setTimeout(()=>{
        s.calibrating=false;if(w.page!=='calibrate')return;
        if(!s.first){s.first=s.xy.slice();s.xy=s.xy.map(v=>-v);w.paint()}
        else{s.bias=s.xy.map((v,i)=>(v+s.first[i])/2);persist('bias',s.bias);s.xy=s.first;back();w.toast('校准完成')}
      },700);
    };
    w.keys(['返回',back],['采集',collect],'演示会在首次采集后模拟设备原地旋转 180°。');
    return w.head('翻转校准',(s.first?'2':'1')+' / 2')+note(s.calibrating?'正在采集，请保持静止':s.first?'已模拟原地旋转 180°':'屏幕朝上，保持静止','每次采集 64 个样本')+w.foot(['采集',s.calibrating?null:collect]);
  }
  const onTarget=error<=s.tol;
  w.keys([s.sound?'静音':'声音',sound],[s.frozen?'恢复':'冻结',freeze],
    '轻触唤出控制，拖动模拟倾斜。长按 A 置零，长按 B 锁定或退出 PIN。',zero,pin);
  w.gesture=(x,y)=>{
    if(s.frozen)return;
    s.xy=[(x-233)/16,(y-233)/16].map(v=>clamp(v,-12,12));
    const aligned=Math.hypot(...s.xy.map((v,i)=>v-s.bias[i]-(s.pin||s.zero)[i]))<=s.tol;
    if(s.sound&&aligned&&!onTarget)feedback(true);
    w.paint();
  };
  const [x,y]=s.xy.map((v,i)=>v-s.bias[i]);
  const signed=v=>(v>=0?'+':'')+nf(v)+'°';
  const status=s.frozen?'HOLD':s.pin?'PIN '+nf(Math.hypot(...s.pin))+'°':'PINPOINT';
  const value=nf(s.pin?Math.hypot(x,y):error).padStart(5,'0')+'°';
  const bg=onTarget?(s.pin?'#185fc8':'#168e49'):'#050505';
  const ticks=Array.from({length:72},(_,i)=>
    '<path d="M233 19V'+(i%6?28:34)+'" transform="rotate('+i*5+' 233 233)"/>').join('');
  const marker=onTarget?'':'<path d="M379 233 361.45 223.41 361.45 242.59Z" fill="white" transform="rotate('+(Math.atan2(-dy,-dx)*180/Math.PI)+' 233 233)"/>';
  const dial='<svg width="466" height="466" viewBox="0 0 466 466">'+
    '<g stroke="#b3b3b3" stroke-width="2">'+ticks+'</g>'+
    '<path d="M81.2 162.2A167.5 167.5 0 0 1 384.8 162.2M81.2 303.8A167.5 167.5 0 0 0 384.8 303.8" fill="none" stroke="white" stroke-width="7"/>'+marker+'</svg>';
  const tools=place(357,55,w.btn(icon('grid'),w.drawer.bind(w),'pill','','aria-label="应用列表"')+
    w.btn('设置',()=>go('options'),'pill')+
    w.btn(icon(s.sound?'sound':'mute'),sound,'pill','','aria-label="提示音"'),249,'level-tools');
  return '<div data-tilt style="background:'+bg+'">'+dial+
    place(98,44,status,296,'','font-size:23px')+
    place(175,104,number(value,'',68))+
    place(277,44,'X '+signed(x)+'　Y '+signed(y),352)+'</div>'+tools;
}
// Shared keypad also accepts physical keyboard and IME input.
function keyboardPage(w){
  const k=w.keyboard;
  const field=()=>$('.field',w.screen);
  const finish=()=>{k.value=field().value;k.finish(k.value)};
  const key=(letters,cycle)=>{
    const el=field();
    if(cycle&&k.last===letters&&now()-k.time<800){
      k.index=(k.index+1)%letters.length;el.value=el.value.slice(0,-1);
    }else k.index=0;
    if(el.value.length<k.limit)el.value+=letters[k.index];
    el.scrollLeft=el.scrollWidth;k.last=letters;k.time=now();
  };
  const mode=m=>{k.mode=m;k.value=field().value;k.last=null;w.paint()};
  const rows=['abc','def','ghi','jkl','mno','pqrs','tuv','wxyz',' '];
  const symbols=Array.from('!"#$%&\'()*+,-./:;<=>?@[\\]^_\x60{|}~');
  const keys=k.mode===0?rows:k.mode===1?rows.map(r=>r.toUpperCase()):k.mode===2?Array.from('123456789'):symbols.slice((k.mode-3)*9,(k.mode-2)*9);
  const modes=['abc','ABC','123','#+='];
  w.keys(['取消',w.back],['完成',finish],'九宫格连续点按选字，也可直接在输入框键入。只使用虚构信息。');
  return w.head(k.label,k.alt?'支持拼音':'模拟输入')+place(94,53,'<input class="field" autocomplete="off" spellcheck="false" aria-label="'+k.label+'" maxlength="'+k.limit+'" value="'+escapeHTML(k.value)+'" placeholder="'+k.hint+'">',344)+
    place(164,196,'<div class="pad">'+keys.map(str=>w.btn(str===' '?'空格':escapeHTML(str),()=>key(str,k.mode<2))).join('')+
      (k.mode>=3?w.btn('下页',()=>mode(k.mode===6?3:k.mode+1),'mode'):'')+
      (k.mode===2?w.btn('0',()=>key('0')):'')+
      w.btn(modes[(k.mode+1)%4],()=>mode(k.mode>=3?0:k.mode+1),'mode')+
      w.btn('退格',()=>{field().value=field().value.slice(0,-1);k.last=null},'mode')+
      (k.mode<2?w.btn('#+=',()=>mode(3),'mode'):'')+'</div>',342)+
    w.foot([k.alt?'自动定位':'取消',k.alt||w.back],[k.alt?'搜索':'完成',finish]);
}
const cities=[
 ['深圳','shenzhen','440300',26],['北京','beijing','110000',18],['上海','shanghai','310000',23],['广州','guangzhou','440100',27],['成都','chengdu','510100',21],['杭州','hangzhou','330100',22],['武汉','wuhan','420100',24],['南京','nanjing','320100',22],['西安','xian','610100',19],['重庆','chongqing','500000',25],['苏州','suzhou','320500',21],['长沙','changsha','430100',23],['天津','tianjin','120000',18],['香港','xianggang','810000',26],['厦门','xiamen','350200',27],['青岛','qingdao','370200',19]
];
function weatherArt(type){
  const rays=Array.from({length:8},(_,i)=>'<path d="M52 6v10" transform="rotate('+i*45+' 52 52)" stroke="#ffc054" stroke-width="6" stroke-linecap="round"/>').join('');
  return '<svg viewBox="0 0 156 140" width="156" height="140"><defs><linearGradient id="sky" x2="0" y2="1"><stop stop-color="#f8f8f8"/><stop offset="1" stop-color="#9acaff"/></linearGradient></defs>'+
    (type===2?'':'<g '+(type===1?'transform="translate(12,7) scale(1.2)"':'')+'>'+rays+'<circle cx="52" cy="52" r="27" fill="#ffbf55"/></g>')+
    (type===1?'':'<path class="cloud" d="M48 116a25 25 0 1 1 4-50 38 38 0 0 1 73 8 21 21 0 0 1-1 42Z" fill="url(#sky)"/>')+
    (type===2?'<path d="M56 122l-5 12m32-12-5 12m31-12-5 12" stroke="#79baff" stroke-width="6" stroke-linecap="round"/>':'')+'</svg>';
}
function weather(w){
  const {s,go,back,page}=w;
  const day=s.day,city=cities[s.city];
  function forecast(i){
    const date=new Date();date.setDate(date.getDate()+i);
    const t=city[3]+[0,1,-1,-3,-1,2,0][i],type=[0,1,0,2,2,0,1][i];
    return {type,t,desc:['多云','晴','小雨'][type],date:(date.getMonth()+1)+' 月 '+date.getDate()+' 日',week:'周'+'日一二三四五六'[date.getDay()],lo:t-4,hi:t+3,rain:[15,5,35,80,65,30,5][i]};
  }
  const f=forecast(day);
  const change=d=>{s.day=clamp(day+d,0,6);w.paint()};
  const refresh=()=>{
    if(!settings.wifi){w.paint();w.toast('网络离线 · 使用缓存');return}
    w.toast('正在刷新…');setTimeout(()=>{s.updated=clock();persist('updated',s.updated);w.paint();w.toast('天气已更新')},560);
  };
  const chooseCity=i=>{s.city=i;persist('city',i);s.day=0;w.home();refresh()};
  const search=()=>{
    if(!settings.wifi)return w.toast('请先打开 Wi-Fi');
    w.keyboard={mode:0,limit:24,label:'选择城市',hint:'城市 / 拼音 / 区划代码',value:'',alt:()=>chooseCity(0),finish:q=>{
      q=q.trim().toLowerCase();if(!q)return chooseCity(0);
      s.matches=cities.filter(c=>c.slice(0,3).some(v=>v.includes(q)));go('results');
    }};go('keyboard');
  };
  if(page==='results')return w.head('搜索结果',s.matches.length+' 个城市')+(s.matches.length?w.list(s.matches.map(c=>['pin',c[0],c[2],()=>chooseCity(cities.indexOf(c))])):note('示例库中没有匹配城市','可试试深圳、上海或北京'))+w.foot(['重新搜索',back]);
  if(page==='days'){
    return w.head('7 日预报',city[0])+w.list(Array.from({length:7},(_,i)=>{
      const d=forecast(i);
      return [['cloud','sun','drop'][d.type],(i===0?'今天':d.week)+' · '+d.desc,d.date,()=>{s.day=i;back()},d.lo+'°  /  '+d.hi+'°',[blue,gold,cyan][d.type]];
    }));
  }
  if(page==='hourly'){
    const hours=Array.from({length:24},(_,i)=>(new Date().getHours()+i)%24);
    const temp=h=>Math.round(f.t-1+3*Math.cos((h-14)*Math.PI/12));
    const line=hours.map((h,i)=>[i*14+14,65-(temp(h)-f.lo)*8].join(',')).join(' ');
    return w.head('24 小时',city[0]+' · 气温趋势')+
      place(96,74,'<svg width="350" height="74"><polyline points="'+line+'" fill="none" stroke="'+blue+'" stroke-width="3"/>'+line.split(' ').map(pair=>'<circle cx="'+pair.split(',')[0]+'" cy="'+pair.split(',')[1]+'" r="3" fill="'+blue+'"/>').join('')+'</svg>',390,'panel')+
      w.list(hours.map((h,i)=>['clock',pad(h)+':00 · '+f.desc,'降水概率 '+Math.min(99,f.rain+i)+'%',null,'<strong>'+temp(h)+'°</strong>']),180,72,3);
  }
  if(page==='details'){
    const pairs=[['天气',f.desc],['夜间','多云'],['体感',f.t+1+'°'],['湿度','68%'],['风向','东南风'],['风力','3 级'],['风速','14 km/h'],['降水概率',f.rain+'%'],['降水',f.type===2?'3.6 mm':'0 mm'],['能见度','14 km'],['气压','1012 hPa'],['紫外线','中等'],['云量','37%'],['预警','无'],['日出','06:18'],['日落','18:52'],['更新',s.updated]];
    return w.head('天气详情',city[0]+' · '+f.week)+w.list(pairs.map(([k,v])=>[null,k,'',null,v]));
  }
  w.keys(['前一天',day?()=>change(-1):null],['后一天',day<6?()=>change(1):null],'横滑换天，点温度看详情，中部下拉刷新，点定位图标选城市。');
  w.swipe=change;w.refresh=refresh;
  return w.head(city[0],(day?f.week:'今天')+' · '+(settings.wifi?f.date:'离线缓存'),['reset',refresh,'刷新天气'],['pin',search,'选择城市'])+
    place(94,152,w.btn(weatherArt(f.type)+number(f.t,'°',105),()=>go('details'),'','gap:18px;width:100%;height:100%'))+
    place(242,46,w.btn(f.desc+'　'+f.lo+'° / '+f.hi+'°　体感 '+(f.t+1)+'° '+icon('next',19),()=>go('details'),'','font-size:22px'))+
    place(303,74,w.btn(icon('drop',26,blue)+'68%',()=>go('details'),'stat')+w.btn(icon('wind',26,teal)+'东南风 3 级',()=>go('details'),'stat'),369,'pair')+
    w.foot(['24 小时',()=>go('hourly'),'clock'],['7 日预报',()=>go('days')]);
}
function syncSettings(w){
  saveSettings();
  for(const a of watches){
    if(a===w||a.page==='control'||a.page==='prefs'||(a.id==='settings'&&a.page!=='fine')||(a.id==='weather'&&a.page==='home'))a.paint();
  }
}
function switchSetting(w,k){settings[k]=!settings[k];syncSettings(w)}
function systemSliders(w,y){
  return ['brightness','volume'].map((k,i)=>place(y+i*91,81,w.slider(i?'音量':'亮度',settings[k],0,100,'%',i?purple:blue,v=>{
    settings[k]=v;saveSettings();
  },'width:100%;height:100%',v=>v,1,i?'sound':'sun'),i?398:444)).join('');
}
function setup(w){
  const {page,go,back}=w,t=settings;
  const face=['数字表盘','指针表盘'];
  const names=[
    ['wifi','Wi-Fi',t.wifi?'Studio_5F · 已连接':'已关闭','wifi'],
    ['ble','蓝牙',t.ble?'BLE 已开启':'BLE 已关闭','ble'],
    ['sun','屏幕','亮度 '+t.brightness+'%','display'],
    ['sound','声音','音量 '+t.volume+'%','sound'],
    ['info','系统信息','ToolBox OS 1.2','info'],
    ['clock','表盘样式',face[t.face],'face'],
    ['phone','手机配置',t.ap?'配置热点已开启':'配置热点','phone'],
    ['power','自动返回 / 关机',t.home?t.home+' 秒 · '+t.off+' 分钟':'永不','power']
  ];
  if(page==='home'||page==='prefs'){
    w.keys(['上一项',()=>$('.list',w.screen).scrollBy({top:-100,behavior:'smooth'})],['下一项',()=>$('.list',w.screen).scrollBy({top:100,behavior:'smooth'})],'上下滚动查看全部设置。顶部连续下拉两次可进入控制中心。');
    return w.head('设置','设备与系统',null,page==='prefs'?['back',back,'返回']:['grid',w.drawer.bind(w),'应用列表'])+
      w.list(names.map(([sym,name,sub,p],i)=>[sym,name,sub,()=>go(p),icon('next',22),[blue,purple,gold,teal,pink,cyan,lime,red][i]]));
  }
  const title=names.find(n=>n[3]===page)?.[1];
  if(page==='wifi'||page==='ble'||page==='phone'){
    const wifi=page==='wifi',phone=page==='phone',k=phone?'ap':page;
    const change=()=>{switchSetting(w,k);if(phone&&t.ap)go('ap')};
    return w.head(title)+w.list([
      [phone?'phone':page,phone?'手机配置':wifi?'Wi-Fi':'Bluetooth',t[k]?'已开启':'已关闭',change,toggle(t[k])],
      [wifi?'wifi':'info',wifi?(t.wifi?'Studio_5F':'未连接'):phone?'配置热点':'BLE '+(t.ble?'已开启':'已关闭'),wifi?(t.wifi?'192.168.1.108 · −54 dBm':'开启后连接已保存网络'):phone?'保留已保存的 Wi-Fi':'低功耗蓝牙',phone&&t.ap?()=>go('ap'):null]
    ])+(wifi?w.foot(['重新配网',()=>{t.ap=true;go('ap')}]):'' );
  }
  if(page==='ap'){
    const leave=()=>{t.ap=false;back();syncSettings(w)};
    w.keys(['退出配网',leave],null);
    return w.head('连接手机','配置热点',null,['back',leave,'退出配网'])+w.list([['wifi','ToolBox-Setup','手机连接此热点'],['phone','192.168.4.1','在手机浏览器打开']])+w.foot(['退出配网',leave]);
  }
  if(page==='display'||page==='sound'){
    const light=page==='display',k=light?'brightness':'volume';
    const change=n=>{t[k]=clamp(n,0,100);syncSettings(w)};
    w.keys(['降低',()=>change(t[k]-1)],['提高',()=>change(t[k]+1)],'横拖调节，也可点按参数条进行微调。');
    return w.head(title,'横拖调节')+place(141,131,w.slider(light?'亮度':'音量',t[k],0,100,'%',light?blue:purple,v=>{t[k]=v;saveSettings()},'width:100%;height:100%',v=>v,1,light?'sun':'sound'))+
      place(291,74,w.btn(icon('minus'),()=>change(t[k]-1),'pill')+w.btn(icon('plus'),()=>change(t[k]+1),'pill'),305,'pair');
  }
  if(page==='info')return w.head(title,'ToolBox OS')+w.list([['info','ToolBox OS','版本 1.2.0'],['timer','M5Stack StopWatch','ESP32-S3'],['sun','AMOLED','466 × 466']]);
  if(page==='face')return w.head(title)+w.list(face.map((v,i)=>[i?'clock':'timer',v,i?'模拟刻度':'数字时间',()=>{t.face=i;syncSettings(w)},t.face===i?icon('check',24,blue):'']));
  if(page==='power')return w.head('电源策略')+w.list([
    ['clock','返回主页','无操作时',()=>go('homeDelay'),t.home?t.home+' 秒':'永不'],
    ['power','自动关机',t.home?'返回主页后':'跟随返回主页策略',t.home?()=>go('offDelay'):null,t.home?t.off+' 分钟':'永不']
  ]);
  const home=page==='homeDelay',k=home?'home':'off';
  return w.head(home?'返回主页':'自动关机')+w.list((home?[30,60,90,0]:[5,10,20,30]).map(n=>['clock',n?n+(home?' 秒':' 分钟'):'永不','',()=>{t[k]=n;saveSettings();back()},n===t[k]?icon('check',24,blue):'']));
}
