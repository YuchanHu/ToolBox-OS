function cameraState(){return {serial:6,params:['1/250','F2.8','400','0 EV','自动','AF-C','广域','开','单张','RAW + JPEG','XAVC S 4K','25p','100M 4:2:2 10bit'],files:[1,2,3,4,5,6].map((id,i)=>({id,name:'DSC0'+(1024-i),movie:i===1,length:48,taken:Date.now()-(1+i*7)*60000})),index:0,shots:30,interval:5,front:0,rear:0,angle:0,paired:saved.paired,preset:saved.preset}}
function camera(w){
  const {s,go,back}=w;
  s.movie=['movie','bleMovie'].includes(w.page);
  if(w.page==='home'){
    const wifi=()=>go(s.paired?'console':'pair');
    const ble=()=>go('bluetooth');
    w.keys(['应用',w.drawer.bind(w)],['Wi-Fi',wifi],'连接和拍摄均为本地模拟，录像期间按 B 停止。');
    return w.head('相机遥控','Sony',['gear',()=>go('feedback'),'反馈设置'],['grid',w.drawer.bind(w),'应用列表'])+
      w.list([['wifi','Wi-Fi 高级控制','拍摄 · 参数 · 回看',wifi,null,blue],['ble','蓝牙遥控','拍照 · 录像',ble,null,teal]],117,125,2);
  }
  return cameraPages(w);
}
function cameraTick(w){w.s.update?.()}

const cameraParameters=[
  ['快门','1/30','1/50','1/60','1/100','1/125','1/250','1/500','1/1000','1/2000','1/4000'],
  ['光圈','F1.8','F2','F2.8','F4','F5.6','F8','F11','F16'],
  ['ISO','自动','100','200','400','800','1600','3200','6400','12800'],
  ['曝光补偿','−2 EV','−1 EV','−0.7 EV','−0.3 EV','0 EV','+0.3 EV','+0.7 EV','+1 EV','+2 EV'],
  ['白平衡','自动','日光','阴天','白炽灯','荧光灯','闪光灯'],
  ['对焦模式','AF-S','AF-C','AF-A','DMF','MF'],
  ['对焦区域','广域','区','中间','点','扩展点'],
  ['防抖','关','开'],
  ['驱动模式','单张','连拍 Hi','连拍 Lo','自拍 2 秒','自拍 10 秒'],
  ['照片格式','RAW','JPEG','HEIF','RAW + JPEG','RAW + HEIF'],
  ['视频格式','XAVC S 4K','XAVC HS 4K','XAVC S HD'],
  ['帧率','24p','25p','30p','50p','60p'],
  ['录制设置','60M 4:2:0 8bit','100M 4:2:2 10bit','140M 4:2:2 10bit']
];
function addMedia(s,movie=false,length=0){
  const id=++s.serial;
  s.files.unshift({id,name:(movie?'C':'DSC')+'0'+(1024+id),movie,length,taken:Date.now()});
  s.index=0;
}
function cameraPages(w){
  const {s,page,go,back,home}=w;
  const wifi=page!=='bluetooth'&&page!=='bleModes'&&!page.startsWith('ble');
  const photo=()=>go(wifi?'photo':'blePhoto'),movie=()=>go(wifi?'movie':'bleMovie');
  const pair=()=>{w.stack=[['home',0]];w.open('pair')};
  const consolePage=()=>{s.paired=true;persist('paired',true);w.stack=[['home',0]];w.open('console')};
  const connect=()=>{
    w.open('waiting');
    setTimeout(()=>{if(w.page==='waiting')w.open('fingerprint')},680);
  };
  const scan=()=>go('scan');
  const media=()=>{s.index=0;go('media')};
  const gallery=()=>{s.index=0;go('gallery')};
  const changeMode=(isMovie)=>w.open(wifi?(isMovie?'movie':'photo'):(isMovie?'bleMovie':'blePhoto'));
  const toggleRecord=()=>{
    if(s.recording!=null){
      addMedia(s,true,Math.max(1,Math.floor((now()-s.recording)/1000)));
      s.recording=null;w.paint();w.toast('录像已保存');
    }else{s.recording=now();w.paint()}
    if(settings.haptic)navigator.vibrate?.(12);
  };
  if(page==='pair'){
    w.keys(['返回',back],['本机键盘',scan],'仅演示连接流程，不会访问网络。请勿输入真实凭据。');
    w.sim=w.btn('模拟已配网',consolePage);
    return w.head('Wi-Fi 配网','选择方式')+w.list([
      ['phone','手机辅助','通过配置热点填写',()=>go('phone')],
      ['key','本机键盘','在圆屏上输入',scan]
    ]);
  }
  if(page==='phone'){
    w.keys(['返回',back],['已填写',connect]);
    return w.head('手机辅助','连接热点')+w.list([['wifi','ToolBox-Camera','手机连接此热点'],['phone','192.168.4.1','在手机浏览器填写凭据']])+w.foot(['模拟已填写',connect]);
  }
  if(page==='scan'){
    const enter=i=>{
      const label=['Wi-Fi 密码','SSH 用户名','SSH 密码'][i];
      w.keyboard={mode:0,limit:[64,128,256][i],hint:i?'仅填示例值':'至少 8 位示例值',label,finish:v=>{
        if(!v||/[^ -~]/.test(v)||(!i&&(v.length<8||v.length===64&&!/^[a-f\d]+$/i.test(v))))return w.toast('请检查格式或长度');
        if(i<2)enter(i+1);else{w.keyboard=null;connect()}
      }};
      if(i)w.paint();else go('keyboard');
    };
    const pick=()=>enter(0);
    w.keys(['取消',back],['选择',pick]);
    return w.head('选择相机','Wi-Fi Direct',['reset',()=>w.toast('找到 1 台相机'),'重新扫描'])+w.list([['camera','DIRECT-A7M5','ILCE-7M5',pick]]);
  }
  if(page==='waiting')return w.head('正在连接')+note(icon('wifi',50,blue),'正在连接 ILCE-7M5');
  if(page==='fingerprint'){
    w.keys(['取消',back],['确认',consolePage]);
    return w.head('核对指纹','SHA256')+note('示例指纹','Z9W5U8j6RyJbNKZ4pE3A<br>mVY7Gf36rB3hJwF3Jsp9KxY')+place(317,42,'与相机显示的指纹核对',315,'sub')+w.foot(['取消',back],['确认',consolePage]);
  }
  if(page==='feedback')return w.head('反馈设置','系统音量 '+settings.volume+'%')+
    w.list([['sound','操作音效','录像自动静音',()=>switchSetting(w,'sound'),toggle(settings.sound)],['phone','振动反馈','浏览器支持时生效',()=>switchSetting(w,'haptic'),toggle(settings.haptic)]])+w.foot(['连接设置',pair]);
  if(page==='bluetooth'){
    const pick=()=>go('blePair');
    const rescan=()=>{settings.ble=true;syncSettings(w);w.toast('找到 1 台相机')};
    w.keys(['返回',back],settings.ble?['连接',pick]:['扫描',rescan]);
    return w.head('蓝牙遥控',settings.ble?'附近相机':'蓝牙已关闭',['reset',rescan,'重新扫描'])+(settings.ble?w.list([['camera','ILCE-7M5','Sony · 点击连接',pick]]):note('蓝牙已关闭','重新扫描将开启蓝牙'))+ring(100,blue);
  }
  if(page==='blePair'){
    const accept=()=>w.open('bleModes');
    w.keys(['取消',back],['配对',accept]);
    return w.head('蓝牙配对')+note(icon('ble',50,blue),'请在相机上确认蓝牙配对')+w.foot(['取消',back],['模拟确认',accept])+ring(100,purple);
  }
  if(page==='bleModes'){
    w.keys(['拍照',photo],['录像',movie]);
    return w.head('蓝牙遥控','已连接')+w.list([['camera','拍照遥控','按 B 释放快门',photo],['movie','录像遥控','按 B 启停录像',movie,null,red]])+w.foot(['断开连接',home]);
  }
  if(page==='console'){
    w.keys(['断开',home],['拍照',photo]);
    const items=[['camera','拍照',photo],['movie','录像',movie],['level','机身控制',()=>go('body')],['photo','相册',gallery]];
    return w.head('ILCE-7M5','<span style="color:'+teal+'">●</span> Wi-Fi 已连接')+
      place(109,247,items.map(([ic,n,fn],i)=>w.btn(icon(ic,38,[blue,red,teal,gold][i])+n,fn,'tile')).join(''),360,'group console-grid')+
      place(367,53,w.btn('自动化',()=>go('automation'))+w.btn('设置',()=>go('feedback')),244,'pair console-links');
  }
  if(['photo','movie','blePhoto','bleMovie'].includes(page)){
    const recording=s.recording!=null;
    const isVideo=page.toLowerCase().includes('movie');
    s.movie=isVideo;
    const p=s.params;
    const deviceInfo=top=>place(top,36,'<span>'+clock()+'</span><span>'+battery()+'本机 '+power.percent+'%</span>'+
      (wifi?'<span>'+battery(78,false)+'相机 78%</span>':''),406,'camera-power');
    if(recording){
      w.locked=true;
      w.keys(null,['停止',toggleRecord],'录像中触控已锁定，按 B 停止。');
      w.tick=()=>{
        $('.recordTime',w.screen).textContent=duration(Math.max(0,Math.floor((now()-s.recording-500)/1000)),true);
        $('.camera-power span',w.screen).textContent=clock();
      };
      return place(60,48,'● REC',250,'rec-label')+
        place(146,94,'<span class="recordTime"></span>')+
        place(244,36,'本机估算',300,'camera-hint')+
        place(283,36,wifi?p[10]+' / '+p[11]:'ILCE-7M5',320)+
        deviceInfo(321)+place(369,50,'KEYB 停止录像',300,'camera-hint')+ring(100,'#ff606d',10);
    }
    const shoot=()=>{addMedia(s);w.toast('快门已释放 · '+s.files[0].name)};
    const params=()=>{s.videoParams=isVideo;go('params')};
    const tab=()=>changeMode(!isVideo);
    w.keys(['返回',back],isVideo?['录像',toggleRecord]:['拍照',shoot],
      '按 B '+(isVideo?'开始或停止录像。录像中锁定触摸与 A 键。':'拍照。')+(wifi?'点相册查看最新媒体。':''));
    const state=isVideo?'就绪 · 机身 M':'机身 M';
    const title=w.head(isVideo?'录像':'拍照',wifi?state:'蓝牙已连接');
    const border=ring(100,isVideo?'#51deb0':blue,4);
    const hint=place(392,38,isVideo?'KEYB 开始录像':'KEYB 拍照',284,'camera-hint');
    if(!wifi)return title+place(122,178,icon(isVideo?'movie':'camera',80,isVideo?teal:blue)+'ILCE-7M5',350,'stack')+
      place(314,58,w.btn(isVideo?'切换拍照':'切换录像',tab,'pill','width:189px;height:58px'))+hint+border;
    const edit=i=>{s.videoParams=isVideo;s.param=i;s.pick=cameraParameters[i].indexOf(p[i]);go('value')};
    const exposure=[0,1,2].map(i=>w.btn('<span>'+cameraParameters[i][0]+'</span><b>'+p[i]+'</b>',()=>edit(i),'exposure')).join('');
    const actions=[['gear','参数',params],['photo','相册',media],isVideo?['camera','拍照',tab]:['movie','录像',tab]];
    return title+place(117,91,exposure,387,'pair')+
      place(220,38,isVideo?p[10]+' / '+p[11]:p[5]+' / '+p[9],398,'camera-info')+
      deviceInfo(263)+place(311,76,actions.map(([ic,label,fn])=>w.btn(icon(ic,25)+label,fn,'tile')).join(''),324,'pair camera-shortcuts')+
      hint+border;
  }
  if(page==='params'){
    const indices=[0,1,2,3,4,5,6,7,...(s.videoParams?[10,11,12]:[8,9])];
    return w.head('拍摄参数',s.videoParams?'录像':'拍照')+w.list(indices.map(i=>[null,cameraParameters[i][0],'',()=>{
      s.param=i;s.pick=cameraParameters[i].indexOf(s.params[i]);go('value')
    },s.params[i]+' '+icon('next',18)]));
  }
  if(page==='value'){
    const values=cameraParameters[s.param],i=s.pick;
    const apply=()=>{s.params[s.param]=values[i];back();w.toast('已应用 '+values[i])};
    const move=d=>{s.pick=clamp(i+d,1,values.length-1);w.paint()};
    w.keys(['取消',back],['应用',apply],'上下滑动或滚动选择数值，按 B 应用。');w.wheel=move;
    return w.head(values[0],'当前 '+s.params[s.param])+[-1,0,1].map(d=>place(111+(d+1)*87,79,
      i+d>0&&i+d<values.length?w.btn(values[i+d],d?()=>move(d):apply,d?'':'pill','width:100%;height:100%;font-weight:600;font-size:'+(d?26:values[i].length>10?33:48)+'px;color:'+(d?'#ababab':blue)):'',d?320:436)).join('')+place(368,59,w.btn('应用',apply,'pill apply'));
  }
  if(page==='body'){
    const action=name=>()=>w.toast('机身 · '+name);
    w.keys(['返回',back],['SET',action('SET')],'转动圆环控制转盘，点四向键和 SET 操作相机。');
    w.dial=steps=>{s.angle+=steps*15;$('.indicator',w.screen).style.transform='rotate('+s.angle+'deg)';feedback()};
    const padKeys=['上','右','下','左'].map((d,i)=>w.btn(icon('next',28),action(d),'','width:60px;height:60px;position:absolute;transform:rotate('+(i*90-90)+'deg) translateX(72px)')).join('');
    const dial='<div data-dial style="display:flex;align-items:center;justify-content:center;width:209px;height:209px;border-radius:50%;background:#1e1e1e"><div class="indicator" style="pointer-events:none;position:absolute;inset:0;border-radius:50%;border:5px solid #343434;border-top-color:'+blue+';transform:rotate('+s.angle+'deg)"></div>'+padKeys+w.btn('SET',action('SET'),'pill','background:#414141;width:80px;height:80px')+'</div>';
    return w.head('机身控制','ILCE-7M5')+place(129,209,dial,209)+
      place(185,90,w.btn('MENU',action('MENU'),'pill','width:103px;height:68px')+w.btn('Fn',action('Fn'),'pill','width:103px;height:68px'),446,'','justify-content:space-between')+
      w.foot(['回放',action('回放'),'play'],['拨轮',()=>go('dials'),'sliders']);
  }
  if(page==='dials'){
    const change=(k,d)=>{s[k]+=d;w.paint();feedback()};
    w.swipe=(_,y,dx)=>change(y<209?'front':'rear',Math.round(dx/28));
    w.keys(['返回',back],null,'横滑拨轮可连续调整，点两侧加减键逐档调整。');
    return w.head('拨轮','自定义按键')+['front','rear'].map((k,i)=>
      place(101+i*111,34,(i?'后':'前')+'拨轮',356,'camera-hint')+
      place(141+i*111,67,w.btn(icon('minus'),()=>change(k,-1),'pill','','aria-label="减少"')+
        '<div class="ribbed" style="background-position:'+s[k]*14+'px 0"><i></i></div>'+
        w.btn(icon('plus'),()=>change(k,1),'pill','','aria-label="增加"'),i?398:354,'dial-strip')).join('')+
      place(342,58,['C1','C2','C3','AF-ON'].map(n=>w.btn(n,()=>w.toast('机身 · '+n),'pill')).join(''),317,'pair');
  }
  if(['media','gallery'].includes(page))return mediaPage(w);
  return automationPage(w);
}

// Local illustrations stand in for camera thumbnails. No network requests.
function thumbnail(file){
  const palette=[['#74a0c6','#f6deaa','#4a748e','#223e5b'],['#f4a27a','#fcdfb2','#b35f5f','#693950'],['#7d8ee4','#f0b8dc','#706da4','#343156'],['#83cbbd','#f2ebbe','#548677','#194a51']][file.id%4];
  const [sky,sun,ridge,near]=palette;
  return `<svg class="scene" preserveAspectRatio="xMidYMid slice" viewBox="0 0 320 180"><rect width="320" height="180" fill="${sky}"/><circle cx="${68+file.id*53%196}" cy="59" r="32" fill="${sun}"/><path fill="${ridge}" d="M0 87L48 54 110 93 188 48 260 95 320 41V180H0Z"/><path fill="${near}" d="M0 107L45 94 105 122 166 97 200 111 271 77 320 94V180H0Z"/><path fill="${sky}" d="M0 139Q95 156 185 130L320 129V180H0Z"/><path stroke="${sun}" stroke-width="2" d="M160 145h55m-25 8h56m-88 6h67"/></svg>`+(file.movie?'<span>▶ '+duration(file.length)+'</span>':'');
}
function mediaPage(w){
  const {s,go,back,page}=w;
  const n=s.files.length;
  if(!n)return w.head('相册')+note('暂无媒体','拍照后可在这里回看');
  const grid=page==='gallery';
  const file=s.files[s.index],first=Math.floor(s.index/4)*4;
  const move=d=>{s.index=clamp((grid?first:s.index)+d*(grid?4:1),0,n-1);w.paint()};
  const view=idx=>{s.index=idx;go('media')};
  const trash=()=>w.confirm('删除媒体','删除 '+file.name+'？','仅删除这条模拟媒体',()=>{
    s.files.splice(s.index,1);s.index=clamp(s.index,0,Math.max(0,n-2));back();w.toast('已删除')
  },'删除');
  w.keys(['返回',back],grid?['查看',()=>view(s.index)]:['删除',trash],grid?'左右或上下滑动翻页。':'左右滑动切换照片或视频。');
  w.swipe=move;w.vertical=move;
  if(grid){
    const shots=s.files.slice(first,first+4).map((f,i)=>w.btn(thumbnail(f),()=>view(first+i),'shot')).join('');
    return w.head('相册',(Math.floor(first/4)+1)+' / '+Math.ceil(n/4),['reset',()=>{s.index=0;w.paint();w.toast('已刷新')},'刷新'])+
      place(104,268,shots,348,'group')+
      (n>4?place(380,50,w.btn(icon('back'),first?()=>move(-1):null,'pill','','aria-label="上一页"')+w.btn(icon('next'),first+4<n?()=>move(1):null,'pill','','aria-label="下一页"'),184,'pair'):'');
  }
  const minutes=Math.floor((Date.now()-file.taken)/60000);
  const gridPage=()=>{if(w.stack.at(-1)?.[0]==='gallery')back();else go('gallery')};
  return w.head('媒体回看',s.index+1+' / '+n,['grid',gridPage,'相册'])+place(105,205,thumbnail(file),356,'shot')+
    place(311,76,file.name+(file.movie?'.MP4':'.JPG')+'<small>'+new Date(file.taken).toLocaleString('zh-CN')+' · '+(minutes?minutes+' 分钟前':'刚刚')+'</small>',344,'stack','gap:0')+place(380,55,w.btn(icon('trash',22)+'删除',trash,'pill delete-media'));
}
function automationPage(w){
  const {s,page,go,back}=w;
  if(page==='automation'){
    return w.head('自动化')+w.list([['clock','间隔拍摄','定时连续拍摄',()=>go('interval')],['sliders','参数预设','保存与应用',()=>go('preset')]]);
  }
  if(page==='interval'){
    const stop=()=>{s.update=null;w.paint();w.toast('已停止')};
    const start=()=>{
      if(s.params[8]!=='单张')return w.toast('请先切换至单张模式');
      s.taken=0;let next=now();
      s.update=()=>{
        if(now()<next)return;
        addMedia(s);s.taken++;next=now()+s.interval*1000;
        if(s.taken===s.shots)s.update=null;
        if(w.page==='interval'){w.paint();if(!s.update)w.toast('拍摄完成')}
      };s.update();
    };
    const working=!!s.update;
    w.keys(working?['停止',stop]:['返回',back],working?null:['开始',start]);
    const count='已完成 '+(s.taken||0)+' / '+s.shots+' 张';
    if(working)return w.head('间隔拍摄','正在拍摄',null,['back',stop,'停止'])+note(count,'每 '+s.interval+' 秒拍摄一张')+w.foot(['停止',stop])+ring(s.taken/s.shots*100,blue);
    const step=(k,d)=>{s[k]=clamp(s[k]+d,1,999);s.taken=0;w.paint()};
    return w.head('间隔拍摄')+['interval','shots'].map((k,i)=>
      place(98+i*111,34,i?'拍摄张数':'拍摄间隔',280,'camera-hint')+
      place(137+i*111,68,w.btn(icon('minus'),s[k]>1?()=>step(k,-1):null,'pill')+
        number(s[k],i?'张':'秒',39)+w.btn(icon('plus'),s[k]<999?()=>step(k,1):null,'pill'),326,'step-line')).join('')+
      place(327,38,count,314,'camera-hint')+place(374,57,w.btn('开始',start,'pill apply'));
  }
  if(page==='preset'){
    const save=()=>{s.preset=s.params.slice();persist('preset',s.preset);w.paint();w.toast('已保存当前参数')};
    return w.head('参数预设')+w.list([['camera',s.preset?'覆盖为当前参数':'保存当前参数','读取相机参数',save],['list','查看并应用',s.preset?'已有预设':'暂无预设',s.preset?()=>go('review'):null]]);
  }
  if(page==='review'){
    const apply=()=>{s.params=s.preset.slice();back();w.toast('已应用并核对参数')};
    w.keys(['取消',back],['应用',apply]);
    return w.head('应用预设？','机身模式 M')+w.list(s.preset.map((v,i)=>[null,cameraParameters[i][0],'',null,v]))+w.foot(['取消',back],['应用',apply]);
  }
}
