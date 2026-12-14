import * as T from './three.module.min.js'
import {bankDistance,smooth,randomSeed,mix} from './world.js'
import {spot,approach,burrow,denPath,denReach} from './den.js'
const {cos,sin,abs,max,min,hypot,PI}=Math
const seasons=['Осень','Зима','Весна','Лето']
const duration=[240,155,190,210]
export const weather={snowpack:{value:0},season:{value:new T.Vector4(1,0,0,0)},frost:{value:new T.Vector2()}}
export function year(){
 const a={index:0,elapsed:0,home:null,sleep:0,years:0}
 // Keep saved elapsed time and the snow/ice curves in the original calendar units.
 // Only passive needs and the calendar share this pace. Actions use real seconds.
 a.secondsPerTick=stats=>stats.dynasty&&a.years>0?4:3
 a.remaining=stats=>(a.length(stats)-a.elapsed)*a.secondsPerTick(stats)
 a.length=stats=>stats.dynasty&&a.years>0?[135,86,67,66][a.index]:duration[a.index]
 // Derive the whole transition from calendar time, including on reload and waking.
 a.climate=stats=>{
  const length=a.length(stats),t=a.elapsed,lead=min(60,length*.32)
  const weights=weather.season.value
  const fade=smooth(0,19,t)
  weights.set(0,0,0,0)
  weights.setComponent(a.index,fade);weights.setComponent((a.index+3)%4,1-fade)
  if(a.index===0&&a.years===0)weights.set(1,0,0,0)
  let snow=0,ice=0
  if(a.index===1||a.index===0&&t>=length-lead){
   const cold=a.index===0?60*(1-(length-t)/lead):60+t
   const cover=smooth(6,79,cold)
   weights.set(1-cover,cover,0,0)
   snow=smooth(0,13,cold)*(.39+.61*smooth(10,55,cold))*(.77+.17*sin(cold*.146)+.06*cos(cold*.37))
   if(a.index===1)snow*=1-smooth(length-19,length,t)
   ice=smooth(13,79,cold)
   // Flowing channels start to open just before spring. Ponds thaw later.
   if(a.index===1)ice*=1-.4*smooth(length-13,length,t)
  }else if(a.index===2){
   ice=.6*(1-smooth(0,20,t))
  }
  weather.snowpack.value=Math.pow(weights.y,.69)
  weather.frost.value.set(snow,ice)
 }
 a.step=(dt,stats)=>{
  if(stats.started&&!stats.lost){
   if(a.sleep>0){
    a.sleep-=dt
    if(a.sleep<=0){
     a.sleep=0;a.index=2;a.elapsed=0
     stats.food=max(12,stats.food-(stats.sleepCost||18))
     a.years++
    }
   }else{
    a.elapsed+=dt/a.secondsPerTick(stats)
    if(a.elapsed>=a.length(stats)){
     a.elapsed-=a.length(stats);a.index=(a.index+1)%4
     if(a.index===1&&!a.home){stats.lost=true;stats.reason='Зима пришла без укрытия'}
     if(a.index===2)a.years++
    }
   }
  }
  a.climate(stats)
 }
 return a
}
function snow(scene){
 const rand=randomSeed(756)
 const geom=new T.BufferGeometry()
 geom.setAttribute('position',new T.Float32BufferAttribute(Array.from({length:3*7600},()=>rand()*26-13),3))
 const U={time:{value:0},...weather,center:{value:new T.Vector3()}}
 const flakes=new T.Points(geom,new T.ShaderMaterial({uniforms:U,transparent:true,depthWrite:false,
  vertexShader:`
  uniform float time;
  uniform vec3 center;
  uniform vec2 frost;
  varying float opacity;
  void main(){
   float seed=fract(position.x*.731+position.z*19.89);
   float size=fract(position.y*11.37);
   float t=time*(.87+.34*size);
   vec3 p=position;
   p.y-=t*(.82+.53*seed);
   p.x+=.39*time+.48*sin(position.y+t)+.67*sin(time*.45+position.z*.15);
   p.z+=.34*sin(t*1.6+position.x)+.56*cos(time*.37);
   p=center+mod(p-center+13.,26.)-13.;
   gl_Position=projectionMatrix*viewMatrix*vec4(p,1.);
   float d=length(p-center);
   gl_PointSize=clamp((8.+24.*size)/max(.2,gl_Position.w),1.2,12.);
   float density=smoothstep(seed,seed+.18,1.18*frost.x);
   opacity=density*(.52+.42*size)*(1.-smoothstep(8.,13.,d))*smoothstep(.2,1.7,gl_Position.w);
  }`,
  fragmentShader:`
   varying float opacity;
   void main(){
    vec2 uv=gl_PointCoord-.5;
    float w=length(vec2(uv.x*1.25+.28*uv.y,uv.y));
    gl_FragColor=vec4(.91,.966,1.,opacity*(1.-smoothstep(.08,.51,w)));
   }`
 }))
 // Draw against the final depth buffer so the water pass cannot erase flakes.
 const layer=new T.Scene()
 flakes.frustumCulled=false;layer.add(flakes);scene.userData.snow=layer
 return p=>{
  layer.visible=weather.frost.value.x>.003
  U.time.value=p.clock;U.center.value.set(p.x,p.y+1.6,p.z)
 }
}
export function camp(scene,world,ui,jaw,saved){
 const cal=year(),snowfall=snow(scene)
 let request=false,site=null,hint='',until=0,stage='find',job=null,draw=null
 let lining=0,collection=0,lastStroke=0
 ui.build.onclick=()=>{if(!site&&update.plan)update.plan();else request=true}
 const stageNames={find:'Рыть берлогу',dig:'Продолжить копку',gather:'Взять траву',line:'Устелить дно',home:'Спать до весны'}
 const active={dig:'Копка',gather:'Сбор травы',line:'Подстилка'}
 function place(next){
  site=next
  world.setDen(site)
  draw=burrow(scene,world,site,weather,jaw)
  scene.userData.digUniforms?.denFrame.value.set(site.work.x,site.work.z,site.dx,site.dz)
 }
 if(saved){
  const {index,elapsed,years}=saved
  Object.assign(cal,{index,elapsed,years})
  if(saved.site){
   place(saved.site);stage=saved.stage;lining=saved.lining;collection=saved.collection
   if(stage==='home')cal.home=site
   lastStroke=Math.floor(18*site.progress)
  }
 }
 function update(p,input,dt,stats){
  if(site)p.denEntrance=site.work
  const canSleep=cal.index===1||stats.dynasty&&cal.index===0
  const required=(stats.sleepCost||18)+6
  const was=cal.index
  const tell=(text,time=3)=>{hint=text;until=p.clock+time}
  const move=abs(input.turn)+abs(input.forward)>.13
  const range=pt=>hypot(p.x-pt.x,p.z-pt.z)
  const target=()=>stage==='gather'?site.grass:site?.work
  const reach=()=>stage==='gather'?2.15:stage==='home'?1.95:denReach
  const ready=()=>!site||range(target())<=reach()
  p.dig=0;p.aligning=false;p.rake=0;p.noseDown=0
  if(job&&move&&!request&&!input.build){job=null;tell('Остановились. Нажмите ещё раз, чтобы продолжить',2)}
  if(request||input.build){
   request=false
   if(job){job=null;tell('Работа приостановлена',1.8)}
   else if(!cal.sleep){
    if(p.climb||p.swim||bankDistance(p.x,p.z)<.2)tell('Сначала выйдите на сухую землю')
    else if(p.hunt||p.signal||stats.meal>0)tell('Дождитесь окончания действия')
    else if(!ready())tell(stage==='gather'?'Подойдите к траве на 2 м':cal.home?'Подойдите к берлоге на 1,9 м':'Идите по стрелке до входа. Копать можно с 6 м')
    else if(cal.home){
     if(canSleep){
      if(stats.food<required)tell('Для спячки нужно '+required+'% сытости')
      else{cal.sleep=3.1;p.speed=0}
     }
    }else{
     if(!site){
      site=spot(world,p)
      if(!site)tell('Поищите сухой склон или корни большого дерева',4)
      else{
       place(site);p.denEntrance=site.work
       stage='dig';stats.started=true
      }
     }
     if(site){
      job=stage==='gather'?approach(world,p,site.grass,null):denPath(world,p,site)
      if(!job)tell(stage==='gather'?'Обойдите траву с другой стороны':'Путь закрыт. Обойдите препятствие и нажмите ещё раз',4)
      else{until=0;p.speed=0;p.turn=0;update.onStart?.()}
     }
    }
   }
  }
  if(job){
   job.elapsed+=dt
   const t=smooth(0,job.duration,job.elapsed)
   if(!job.arrived){
    const x=mix(job.x,job.end.x,t),z=mix(job.z,job.end.z,t)
    p.phase+=(hypot(x-p.x,z-p.z)+abs(job.angle*(t-(job.last||0)))*.37)/1.247
    p.x=x;p.z=z;p.yaw=job.yaw+job.angle*t
    job.last=t;job.arrived=t===1;p.aligning=true
    if(job.arrived&&job.next)job=job.next
   }else if(stage==='dig'){
    const q=site.progress=min(1,site.progress+dt*(1+(update.help||0))/7.2)
    const strokes=q*18
    p.rake=strokes*PI
    p.dig=smooth(0,.04,q)*(1-smooth(.94,1,q))
    p.noseDown=p.dig*(.65+.22*sin(2*p.rake-.7))
    if(Math.floor(strokes)>lastStroke){
     lastStroke=Math.floor(strokes);p.scoops=(p.scoops||0)+1
    }
    if(q===1){stage='gather';job=null;tell('Нора выкопана. Соберите сухую траву по стрелке',4)}
   }else if(stage==='gather'){
    collection=min(1,collection+dt/1.26)
    p.noseDown=sin(PI*collection)
    if(collection===1){stage='line';job=null;tell('Отнесите траву ко входу в берлогу',3)}
   }else if(stage==='line'){
    lining=min(1,lining+dt*(1+(update.help||0))/3.6)
    p.rake=lining*PI*8;p.dig=.77*sin(PI*lining);p.noseDown=.85*sin(PI*lining)**.46
    if(lining===1){stage='home';cal.home=site;job=null;tell('Берлога готова')}
   }
  }
  cal.step(dt,stats)
  world.setFrost(weather.frost.value.y,weather.snowpack.value)
  if(cal.index!==was&&cal.index===2)tell('Наступила весна')
  stats.sleeping=cal.sleep>0;stats.winter=cal.index===1
  p.working=!!job
  p.carry=stage==='line'&&lining<.32
  if(site){
   const u=scene.userData.digUniforms
   if(u)u.digging.value=site.progress
   draw(p,stage,lining)
  }
  snowfall(p)
  const remaining=Math.ceil(cal.remaining(stats))
  const period=seasons[cal.index]+'  ·  '+Math.floor(remaining/60)+':'+String(remaining%60).padStart(2,'0')
  if(ui.time.textContent!==period)ui.time.textContent=period
  ui.time.classList.toggle('urgent',remaining<=60&&!cal.home&&cal.index===0)
  ui.veil.hidden=!cal.sleep
  ui.veil.style.opacity=cal.sleep?String(min(1,(3.1-cal.sleep)*2,cal.sleep*2.7)):0
  const aim=target(),meters=aim?(range(aim)<10?range(aim).toFixed(1).replace('.',','):Math.round(range(aim)))+' м':''
  const bearing=aim?Math.atan2(p.z-aim.z,aim.x-p.x)-p.yaw:0
  ui.arrow.toggleAttribute?.('hidden',!aim||!!job||range(aim)<.45)
  ui.arrow.style.transform='rotate('+(-bearing)+'rad)'
  ui.build.hidden=!!cal.home&&!(canSleep&&ready())||cal.sleep>0
  const percent=site?Math.floor(100*(stage==='dig'?site.progress:stage==='gather'?collection:lining)):0
  const action=job?'Прервать':!site&&update.plan?'Строительство':stage==='dig'&&!site.progress?'Копать':stageNames[stage]
  ui.build.classList?.toggle('ready',!!site&&ready()&&!job)
  if(ui.build.textContent!==action){ui.build.textContent=action;ui.build.ariaLabel=action+' · B'}
  const status=job?(p.aligning?'Подходим · '+meters:active[stage]+' · '+percent+'%'):!site?'До зимы нужна берлога':
   stage==='gather'?'Трава · '+meters:stage==='home'?'Берлога · '+meters:'Вход · '+meters
  if(ui.home.textContent!==status)ui.home.textContent=status
  ui.home.parentElement?.toggleAttribute('hidden',!!cal.home)
  stats.shelterNote=until>p.clock?hint:job?(p.aligning?(stage==='gather'?'Идём за травой':'Идём ко входу'):stage==='dig'?(site.progress<.22?'Разгребаем лесную подстилку':site.progress<.78?'Углубляем нору':'Расчищаем вход'):
   stage==='gather'?'Собираем сухую траву':'Уминаем подстилку'):
   stage==='gather'?(ready()?'Остановитесь и возьмите траву':'Соберите сухую траву для подстилки'):
   stage==='line'?(ready()?'Остановитесь и устелите дно':'Вернитесь ко входу с травой'):
   stage==='dig'?(ready()?'Нажмите «'+action+'» один раз. Медведь сам подойдёт ко входу':'Идите по стрелке до входа · осталось '+meters):''
  return !!job||cal.sleep>0
 }
 update.activity=()=>job?.arrived?stage:null
 update.calendar=cal
 update.site=()=>site
 update.claim=next=>{
  if(site)return false
  place(next);stage='dig';until=0
  return true
 }
 update.save=()=>({index:cal.index,elapsed:cal.elapsed,years:cal.years,site,stage,collection,lining})
 return update
}
