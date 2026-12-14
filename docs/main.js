import * as T from './three.module.min.js'
import {actions as actionSounds} from './actions.js'
import {construction} from './construction.js'
import {campaign,restore} from './dynasty.js'
import {familyScene} from './family.js'
import {landmarks} from './landmarks.js'
import {journal} from './journal.js'
import {camp} from './seasons.js'
import {wildlife} from './wildlife.js'
import {createBear} from './bear.js'
import {forest} from './forest.js'
import {makeLens} from './lens.js'
import {buildWorld,player,boom,damp,bankDistance} from './world.js'
const $=q=>document.querySelector(q),canvas=$('canvas'),status=$('#status')
const clamp=T.MathUtils.clamp
let audio,riverGain,foley
async function sound(){
 if(!audio){
  const ctx=audio=new AudioContext(), wind=ctx.createBuffer(1,ctx.sampleRate*6,ctx.sampleRate)
  foley=actionSounds(ctx)
  let data=wind.getChannelData(0),last=0
  for(let i=0;i<data.length;i++){last=.985*last+.015*(Math.random()*2-1);data[i]=last*.47}
  const source=ctx.createBufferSource(),filter=ctx.createBiquadFilter(),lfo=ctx.createOscillator(),gain=ctx.createGain()
  source.buffer=wind;source.loop=true;filter.frequency.value=670;lfo.frequency.value=.13;gain.gain.value=370
  lfo.connect(gain).connect(filter.frequency);source.connect(filter).connect(ctx.destination);lfo.start();source.start()
  const current=ctx.createBiquadFilter()
  current.type='bandpass';current.frequency.value=1780;current.Q.value=.49
  riverGain=ctx.createGain();riverGain.gain.value=0
  source.connect(current).connect(riverGain).connect(ctx.destination)
  function call(){
   if(ctx.state==='running'){
    const base=1950+Math.random()*950
    for(let i=0;i<2+Math.random()*3;i++){
     let t=ctx.currentTime+.19*i,o=ctx.createOscillator(),g=ctx.createGain()
     o.frequency.setValueAtTime(base,t);o.frequency.exponentialRampToValueAtTime(base*(1.17+.28*Math.random()),t+.079)
     o.frequency.exponentialRampToValueAtTime(base*.97,t+.14)
     g.gain.setValueAtTime(0,t);g.gain.linearRampToValueAtTime(.017,t+.032);g.gain.exponentialRampToValueAtTime(.00001,t+.14)
     o.connect(g).connect(ctx.destination);o.start(t);o.stop(t+.15)
    }
   }
   setTimeout(call,2800+Math.random()*7000)
  }
  setTimeout(call,920);await ctx.resume()
 }else if(audio.state==='running')await audio.suspend()
 else await audio.resume()
 setButton('#audio',audio.state==='running','Включить звуки леса','Выключить звуки леса')
}
function setButton(q,on,a,b){$(q).ariaPressed=String(on);$(q).ariaLabel=on?b:a}
const {sin,cos,hypot,min,max,exp,PI}=Math
const vec=(...a)=>new T.Vector3(...a)
function controls(){
 let buttons=new Set(),drag=null
 const state={paused:false,cinema:false,orbit:-.315,tilt:.172,zoom:1,free:2.5,axisX:0,axisY:0}
 const sprint=$('#sprint')
 let runner=null
 const stopRun=()=>{runner=null;sprint.classList.remove('held')}
 sprint.onpointerdown=e=>{
  if(state.paused)return
  runner=e.pointerId;sprint.setPointerCapture(runner);sprint.classList.add('held')
 }
 sprint.onlostpointercapture=sprint.onpointercancel=stopRun

 function pause(){
  state.paused=!state.paused
  setButton('#toggle',state.paused,'Пауза','Продолжить')
  $('#viewer').classList.toggle('paused',state.paused)
  buttons.clear();stopRun();release();drag=null;fingers.clear()
 }
 function film(){
  state.cinema=!state.cinema
  $('#viewer').classList.toggle('cinema',state.cinema)
  setButton('#film',state.cinema,'Кинорежим','Обычный режим')
 }
 function center(){
  state.orbit=0;state.zoom=1;state.tilt=.172;state.free=0;state.aim=false
 }
 let build=false
 const actions={KeyX:()=>state.expeditions?.(),KeyN:()=>{if(!state.paused)state.track?.()},KeyM:()=>state.town?.(),KeyV:()=>state.openPlan?.(),KeyG:()=>{if(!state.paused)state.labor=true},KeyJ:()=>state.journal?.(),KeyE:()=>{if(!state.paused)state.swat=true},KeyH:()=>{if(!state.paused)state.interact="call"},KeyF:()=>{if(!state.paused)state.interact=true},KeyB:()=>{if(!state.paused)build=true},KeyC:film,KeyR:center,Space:pause,KeyP:pause,Escape:()=>{if(state.cinema)film();else pause()}}
 let timer
 function show(){
  $('#viewer').classList.add('awake')
  clearTimeout(timer);timer=setTimeout(()=>$('#viewer').classList.remove('awake'),2400)
 }
 window.addEventListener('pointermove',show)
 window.addEventListener('pointerdown',show)
 const movement=['KeyW','KeyS','KeyA','KeyD','ArrowLeft','ArrowRight','ArrowUp','ArrowDown','ShiftLeft','ShiftRight']
 window.addEventListener('keydown',e=>{
  if(e.ctrlKey||e.altKey||e.metaKey||e.target.tagName==='INPUT'&&e.code.startsWith('Arrow'))return
  if(state.overview){
   if(e.code==='Tab'||e.target.tagName==='BUTTON'&&['Enter','Space'].includes(e.code))return
   e.preventDefault()
   if(!e.repeat)state.townKey(e.code)
   return
  }
  if(state.planning){
   if(e.code==='Tab')return
   if(e.target.closest?.('#construction button')&&e.code==='Space')return
   e.preventDefault()
   if(!e.repeat||movement.includes(e.code))state.planKey(e.code)
   return
  }
  if($('#book').open){
   if((e.code==='KeyJ'||e.code==='KeyX')&&!e.repeat)state.journal()
   return
  }
  if(!state.cinema || !movement.includes(e.code))show()
  if(e.target.tagName==='BUTTON'&&(e.code==='Enter'||e.code==='Space'))return
  if(actions[e.code]){e.preventDefault();if(!e.repeat)actions[e.code]()}
  if(movement.includes(e.code)){if(!e.repeat)buttons.add(e.code);e.preventDefault()}
 })
 window.addEventListener('keyup',e=>buttons.delete(e.code))
 const release=()=>{state.aim=state.moving=false;releaseDrive();releaseTurn()}
 window.addEventListener('blur',()=>{buttons.clear();release();stopRun();fingers.clear();drag=null})
 document.addEventListener('visibilitychange',()=>{if(document.hidden&&!state.paused){if(state.planning)state.planKey('Escape');state.closeTown?.();pause()}})
 $('#toggle').onclick=pause;$('#film').onclick=film;$('#reset').onclick=center
 $('#audio').onclick=sound
 if(!document.fullscreenEnabled)$('#expand').style.display='none'
 $('#expand').onclick=()=>document.fullscreenElement?document.exitFullscreen():$('#viewer').requestFullscreen()
 document.onfullscreenchange=()=>{$('#expand').ariaLabel=document.fullscreenElement?'Выйти из полноэкранного режима':'На весь экран'}
 for(const el of document.querySelectorAll('button'))el.addEventListener('click',()=>el.blur())
 const fingers=new Map()
 const gap=()=>{const [a,b]=fingers.values();return hypot(a.clientX-b.clientX,a.clientY-b.clientY)}
 let pinch=0
 canvas.onpointerdown=e=>{
  if(fingers.size>1)return
  fingers.set(e.pointerId,e);canvas.setPointerCapture(e.pointerId)
  drag=e
  if(fingers.size===2){pinch=gap();state.aim=false}
 }
 canvas.onpointermove=e=>{
  if(!fingers.has(e.pointerId))return
  fingers.set(e.pointerId,e)
  if(fingers.size===2){
   const next=max(4,gap())
   state.zoom=clamp(state.zoom*pinch/next,.55,1.67);pinch=next
  }else if(drag){
   const scale=e.pointerType==='touch'?.008:.006
   if(e.clientX!==drag.clientX)state.aim=e.pointerType!=='touch'&&e.buttons!==2&&state.moving
   state.orbit-=(e.clientX-drag.clientX)*scale
   state.orbit=Math.atan2(sin(state.orbit),cos(state.orbit))
   state.tilt=clamp(state.tilt+(e.clientY-drag.clientY)*scale*.67,-.08,.87)
  }
  state.manual=true;state.free=1.35;drag=e
 }
 canvas.onlostpointercapture=canvas.onpointercancel=e=>{
  fingers.delete(e.pointerId);drag=fingers.values().next().value||null
 }
 canvas.oncontextmenu=e=>e.preventDefault()
 canvas.ondblclick=center
 canvas.onwheel=e=>{e.preventDefault();if(state.planning)return;state.zoom=clamp(state.zoom*exp(e.deltaY*.0011),.55,1.67)}
 // Each thumb owns a single axis and its own pointer capture.
 function axisPad(pad,knob,axis){
  let pointer=null
  const steer=axis==='axisX'
  function move(e){
   if(pointer!==e.pointerId)return
   const rect=pad.getBoundingClientRect()
   const size=steer?rect.width:rect.height
   const delta=(steer?e.clientX-rect.x:e.clientY-rect.y)-size*.5
   const pos=clamp(delta/(size*.35),-1,1)
   const amount=max(0,(abs(pos)-.105)/.895)
   state[axis]=Math.sign(pos)*amount*(steer?.56+.44*amount:1)
   knob.style.transform=(steer?'translateX(':'translateY(')+pos*size*.30+'px)'
   if(steer&&amount){state.aim=false;state.free=0}
  }
  function stop(e){
   if(e&&pointer!==e.pointerId)return
   state[axis]=0;pointer=null;knob.style.transform='none'
  }
  pad.onpointerdown=e=>{
   if(pointer!==null||state.paused||state.planning||state.overview)return
   pointer=e.pointerId;pad.setPointerCapture(pointer);move(e)
  }
  pad.onpointermove=move
  pad.onpointerup=pad.onlostpointercapture=pad.onpointercancel=stop
  return stop
 }
 const releaseDrive=axisPad($('#stick'),$('#knob'),'axisY')
 const releaseTurn=axisPad($('#turnStick'),$('#turnKnob'),'axisX')
 const active=(...keys)=>Number(keys.some(k=>buttons.has(k)))
 return {state,pause,release:()=>{
  stopRun();release();drag=null;fingers.clear();buttons.clear()
  state.swat=state.interact=state.labor=build=false
 },read(dt){
  let forward=clamp(active('KeyW','ArrowUp')-active('KeyS','ArrowDown')-state.axisY,-1,1)
  let turn=clamp(active('KeyA','ArrowLeft')-active('KeyD','ArrowRight')-state.axisX,-1,1)
  const run=runner!==null||!!active('ShiftLeft','ShiftRight')||state.axisY<-.9
  if(runner!==null&&forward>=0)forward=1
  if(run&&forward===0&&!active('KeyS','ArrowDown'))forward=1
  state.moving=forward>.12
  if(!state.moving||abs(turn)>.12||abs(state.orbit)<.024)state.aim=false
  if(state.aim)turn=clamp(state.orbit*3.1,-1,1)
  state.manual=!!drag||state.manual&&state.free>0
  if(!state.paused&&!drag&&(abs(forward)+abs(turn)>.05)){
   state.free-=dt
   if(state.free<=0&&!state.aim)state.orbit=damp(state.orbit,0,abs(state.axisX)>.01?10:4.2,dt)
  }
  const intent={forward,turn,run,aim:!!state.aim,build,interact:state.swat?'swat':state.interact,labor:state.labor}
  state.labor=false
  state.swat=state.interact=false
  build=false
  return intent
 }}
}
const compass=$('#rose'),denPin=$('#denPin'),denRange=$('#denRange')
 const dialScale=159
 let compassLimit=0
 const ticks=[]
 for(let i=0;i<48;i++){
  const t=document.createElement('span')
  t.textContent=i%12===0?['С','В','Ю','З'][i/12]:i%6===0?'◆':''
  compass.append(t);ticks.push(t)
 }
 function bearings(yaw,p){
  let marker=Infinity
  if(p.denEntrance){
   const dx=p.denEntrance.x-p.x,dz=p.denEntrance.z-p.z,meters=hypot(dx,dz)
   const angle=yaw+Math.atan2(dz,dx)
   const offset=meters<.5?0:Math.atan2(sin(angle),cos(angle))*dialScale
   marker=clamp(offset,-compassLimit,compassLimit)
   if(denPin.hidden)denPin.hidden=false
   denPin.style.transform='translateX('+marker+'px)'
   const side=offset<-compassLimit?'left':offset>compassLimit?'right':''
   if(side!==(denPin.dataset.side||'')){
    if(side)denPin.dataset.side=side
    else denPin.removeAttribute('data-side')
   }
   const label=Math.round(meters)+' м'
   if(denRange.textContent!==label){
    denRange.textContent=label
    denPin.setAttribute('aria-label','Берлога · '+label)
   }
  }
  ticks.forEach((t,i)=>{
   let a=i*PI/24+yaw
   const x=Math.atan2(sin(a),cos(a))*dialScale
   t.style.transform='translateX('+x+'px)'
   t.style.visibility=abs(x)<170&&abs(x-marker)>22?'visible':'hidden'
  })
 }
 const abs=Math.abs
function cameraRig(camera,world,state){
 let yaw=-.315,tilt=.172,arm=4.4,baseY=world.ground(0,0),zoom=1,film=0,raised=0,bank=0,wide=0,working=0,hunting=0,meeting=0,side=1
 const pivot=vec(),desired=vec(),direction=vec()
 return (p,dt)=>{
  film=damp(film,Number(state.cinema),3.1,dt)
  wide=damp(wide,p.climb?.flex&&!state.manual?1:0,3.8,dt)
  // A quiet two-shot only when the player stops facing the other bear.
  const other=p.meeting
  const face=other&&!state.manual&&!p.hunt&&!p.working&&!p.climb&&abs(p.speed)<.48&&
   (other.x-p.x)*cos(p.yaw)-(other.z-p.z)*sin(p.yaw)>1
  if(face&&meeting<.001){
   pivot.set((p.x+other.x)*.5,p.y+.88,(p.z+other.z)*.5)
   const space=sign=>{
    const a=p.yaw+sign*.82
    desired.set(pivot.x-5*cos(a),pivot.y+1.55,pivot.z+5*sin(a))
    return boom(world,pivot,desired)
   }
   side=space(1)>=space(-1)?1:-1
  }
  meeting=damp(meeting,face?1:0,face?3.8:6,dt)
  working=damp(working,(p.working||p.signal&&!other)&&!state.manual?1:0,p.swat?12:3.8,dt)
  const shot=state.manual?0:p.hunt?.view||0
  hunting=damp(hunting,shot,8,dt)
  // Choose once per catch. A tree between the chase and profile views
  // would otherwise force the boom overhead in the middle of the strike.
  if(p.hunt&&!p.hunt.cameraSide){
   const h=p.hunt
   pivot.set(p.x+.69*cos(p.yaw),p.y+.73,p.z-.69*sin(p.yaw))
   const clearance=side=>{
    let room=4
    for(let i=1;i<=7;i++){
     const a=p.yaw+side*i*.2
     desired.set(pivot.x-4*cos(a),pivot.y+1,pivot.z+4*sin(a))
     room=min(room,boom(world,pivot,desired))
    }
    return room
   }
   const near=clearance(h.side)
   h.cameraSide=near<3.16&&clearance(-h.side)>near+.23?-h.side:h.side
  }
  const flank=shot*(p.hunt?.cameraSide||0)*(p.hunt?.deer?1.12:1.41)
  const swing=p.swat&&!state.manual
  const sideView=swing?1.18*p.swat.side:working*.97+flank+side*meeting*.82
  bank=damp(bank,p.climb&&!state.manual?(p.climb.tree?-1.13:-.64):sideView,swing?11:shot?8:3.6,dt)
  let delta=p.yaw-.74*(p.assist||0)+state.orbit+bank-yaw
  yaw+=Math.atan2(sin(delta),cos(delta))*(1-exp(-(swing?15:abs(state.axisX)>.01?17:state.free>0?13:9-film*3+4*shot)*dt))
  tilt=damp(tilt,state.tilt+.15*meeting+.21*working+.084*hunting,11,dt)
  zoom=damp(zoom,state.zoom,7,dt)
  const jump=p.climb?.jump?p.climb.lift:0
  const landing=sin(PI*p.land/.18)
  const followY=p.y-.54*jump
  baseY=damp(baseY,followY,7.3-film*2.7,dt)
  const speed=clamp(abs(p.speed)/4.85,0,1)
  camera.fov=damp(camera.fov,46+7*speed-film*6+wide*9,4.1,dt)
  camera.updateProjectionMatrix()
  let range=zoom*(4.92+film*1.15+speed*.21+max(0,1.15-camera.aspect)*1.6)
  const ahead=.085+.29*speed-.83*sin(p.tilt)
  range+=.32*sin(p.tilt)+wide*1.1-hunting*zoom*(p.hunt?.deer?.32:1.04)*min(1,camera.aspect)
  pivot.set(p.x+ahead*cos(yaw),max(followY+.74,baseY+.882)+.12*jump-.057*landing-.78*sin(p.tilt)+.027*p.recoil,p.z-ahead*sin(yaw))
  pivot.x+=working*.86*cos(p.yaw);pivot.z-=working*.86*sin(p.yaw)
  pivot.y-=.31*working+.21*hunting+.42*(1-(p.size||1))
  pivot.x+=.59*hunting*cos(p.yaw);pivot.z-=.59*hunting*sin(p.yaw)
  if(other){
   pivot.x+=(other.x-p.x)*meeting*.46
   pivot.z+=(other.z-p.z)*meeting*.46
   pivot.y+=(other.y-p.y)*meeting*.4
   range+=meeting*(.7+max(0,1-camera.aspect)*2.1)
  }
  if(wide>0){
   pivot.x+=.53*wide*cos(p.yaw);pivot.z-=.53*wide*sin(p.yaw)
   pivot.y+=wide*.38
  }
  direction.set(-cos(yaw)*cos(tilt),sin(tilt),sin(yaw)*cos(tilt))
  desired.copy(pivot).addScaledVector(direction,range)
  // Find the lowest angle that clears a crest behind the bear.
  let lift=0,clearance=boom(world,pivot,desired,p.climb?.ob)
  while(clearance<min(range-.02,3.16)&&lift<1.24-tilt){
   lift+=.085
   const high=tilt+lift
   direction.set(-cos(yaw)*cos(high),sin(high),sin(yaw)*cos(high))
   desired.copy(pivot).addScaledVector(direction,range)
   clearance=boom(world,pivot,desired,p.climb?.ob)
  }
  raised=max(lift,damp(raised,lift,4.2,dt))
  const high=tilt+raised
  direction.set(-cos(yaw)*cos(high),sin(high),sin(yaw)*cos(high))
  desired.copy(pivot).addScaledVector(direction,range)
  clearance=boom(world,pivot,desired,p.climb?.ob)
  arm=min(clearance,damp(arm,clearance,5.6,dt))
  camera.position.copy(pivot).addScaledVector(direction,arm)
  camera.position.y=max(camera.position.y,world.ground(camera.position.x,camera.position.z)+.32,bankDistance(camera.position.x,camera.position.z)<3.4?world.level(camera.position.x,camera.position.z)+.22:-Infinity)
  let kick=p.impact*p.impact*p.force
  camera.position.y+=.034*kick*sin(p.clock*42)+(.009+.016*p.run)*p.gait*sin(p.phase*4*PI-.7)
  camera.lookAt(pivot)
  bearings(yaw,p)
  camera.rotateZ(-.008*p.turn-.013*kick*p.side)
 }
}
// A separate, playable time lapse. No survival timer or journal writes.
function winterScene(world,p,calendar,state){
 const panel=$('#winterScene'),slider=$('#winterTime'),label=$('#winterLabel'),replay=$('#snowReplay')
 $('#viewer').classList.add('winterDemo')
 panel.hidden=false
 const params=new URLSearchParams(location.search),tracks=params.has('tracks')
 const land=tracks||params.has('ground')
 const x=land?0:60.9,z=land?0:26
 Object.assign(p,{x,z,y:world.ground(x,z)})
 state.orbit=land?-.22:0;state.tilt=land?.38:.225
 if(land)state.zoom=1.12
 let cursor=tracks?.98:0,playing=!tracks
 if(tracks){state.tilt=.56;slider.value='980'}
 const stats={started:false}
 function toggle(run){
  playing=run
  replay.textContent=run?'Ⅱ':cursor>=1?'↻':'▶'
  replay.ariaLabel=run?'Остановить смену погоды':cursor>=1?'Показать заново':'Продолжить смену погоды'
 }
 replay.onclick=()=>{
  if(cursor>=1)cursor=0
  toggle(!playing)
 }
 slider.oninput=()=>{cursor=slider.valueAsNumber/1000;toggle(false)}
 toggle(playing)
 return {
  update(input,dt){
   if(playing){
    cursor=min(1,cursor+dt/30)
    slider.value=String(Math.round(cursor*1000))
    if(cursor===1)toggle(false)
   }
   const t=cursor*84-3
   calendar.calendar.index=t<60?0:1
   calendar.calendar.elapsed=t<60?180+t:t-60
   const phase=t<2?'Поздняя осень':t<27?'Первый снег':t<53?(land?'Снежный покров':'Ледостав'):'Зима'
   if(label.textContent!==phase){label.textContent=phase;slider.setAttribute('aria-valuetext',phase)}
   calendar(p,{...input,build:false},dt,stats)
   return false
  },
  draw(){}
 }
}

async function init(){
 const renderer=new T.WebGLRenderer({canvas,antialias:false,powerPreference:'high-performance'})
 const scene=new T.Scene(),camera=new T.PerspectiveCamera(46,1,.045,178)
 const world=buildWorld(),controller=player(world),p=controller.p
 const body=new T.Group();scene.add(body)
 const preview=new URLSearchParams(location.search).get('winter')==='1'
 const prior=preview?null:restore()
 const pondView=preview&&!new URLSearchParams(location.search).has('ground')&&!new URLSearchParams(location.search).has('tracks')
 const environment=forest(scene,world,renderer,pondView?{x:60.9,z:26,y:world.ground(60.9,26)}:prior?{...prior.player,y:world.ground(prior.player.x,prior.player.z)}:p)
 const pelt=await new T.TextureLoader().loadAsync('./coat.webp')
 pelt.wrapS=pelt.wrapT=T.RepeatWrapping
 pelt.anisotropy=Math.min(8,renderer.capabilities.getMaxAnisotropy())
 const bear=createBear(body,pelt),update=await environment
 const hunt=wildlife(scene,world,{panel:$('#survival'),percent:$('#percent'),bar:$('#energy'),fish:$('#fish'),game:$('#game'),note:$('#notice'),over:$('#over'),goal:$('#goal')})
 if(prior){
  Object.assign(p,prior.player)
  p.y=world.ground(p.x,p.z)
  Object.assign(hunt.state,prior.stats)
 }
 const calendar=camp(scene,world,{build:$('#dig'),time:$('#season'),arrow:$('#homeDir'),home:$('#homeText'),veil:$('#night')},bear.jaw,prior?.camp)
 const render=makeLens(renderer,camera)
 const control=controls(),{state,read}=control,cameraStep=cameraRig(camera,world,state)
 hunt.state.preview=preview
 const game=campaign(world,p,hunt.state,calendar,prior?.life)
 const scenery=preview?null:landmarks(scene,world,game)
 const relatives=familyScene(scene,world,bear,game)
 const build=preview?winterScene(world,p,calendar,state):construction(scene,world,camera,canvas,p,hunt.state,game,calendar,control)
 const hud=preview?()=>{hunt.state.food=100}:journal(game,p,hunt.state,calendar,control)
 const paw=(x,z,side,front)=>foley?.step(world,p,x,z,side,front)
 let ratio=min(devicePixelRatio,1.52),last=0,frames=0,slow=0,limited=false,hit=0
 let localEye=vec(),landings=0,snaps=0,crashes=0,scoops=0
 function resize(){
  let w=canvas.clientWidth,h=canvas.clientHeight
  compassLimit=max(12,compass.parentElement.clientWidth*.5-21)
  camera.aspect=w/h;camera.updateProjectionMatrix()
  renderer.setPixelRatio(min(ratio,Math.sqrt(2350000/(w*h))))
  renderer.setSize(w,h,false)
 }
 resize();addEventListener('resize',resize)
 function frame(now){
  const elapsed=last?(now-last)*.001:.016,dt=min(.095,elapsed);last=now
  if(!state.paused&&!state.planning&&elapsed<.6){
   frames++;slow+=min(.12,elapsed)
   if(frames===36){
    const average=slow/frames
    if(average>.034||average<.021){
     const next=average>.034?max(.76,ratio*.84):min(devicePixelRatio,1.52,ratio+.08)
     if(Math.abs(ratio-next)>.01){ratio=next;resize()}
     limited=average>.034
    }
    frames=slow=0
   }
  }
  bear.detail(limited&&state.zoom>.76&&!state.cinema)
  const input=read(dt)
  if(p.climb&&!state.manual)state.orbit=damp(state.orbit,0,2.1,dt)
  if(!preview&&!state.paused&&!state.planning&&input.build&&!calendar.site()){
   state.openPlan();input.build=false
  }
  if(!state.paused&&!state.planning){
   const busy=build.update(input,dt)
   scene.userData.tracks.advance(dt)
   const eating=busy||p.signal||p.hunt||hunt.state.meal>.32
   const before=p.yaw
   if(eating||p.climb)state.aim=false
   controller.step(dt,eating?{forward:0,turn:0,run:false}:input)
   // Keep the dragged heading fixed in world space as the body turns under it.
   if(state.aim&&!p.climb){
    const error=state.orbit-(p.yaw-before)
    state.orbit=error*state.orbit<0?0:error
   }
   hunt.update(p,dt,preview||busy||!!p.signal)
   game.step(dt,!preview&&input.interact)
   hud()
   if(game.sound){
    if(game.sound==='swat'||game.sound==='miss')foley?.swipe(game.sound==='swat')
    else if(game.sound==='bite')foley?.impact(false)
    else if(game.sound==='mark')foley?.dig(true)
    else foley?.voice(game.sound)
    game.sound=''
   }
   if(p.hunt?.hit&&!p.hunt.sounded){
    p.hunt.sounded=true;foley?.hunt(p.hunt.fish)
   }
   if((p.scoops||0)!==scoops){scoops=p.scoops;foley?.dig(!calendar.activity())}
   if(snaps!==p.snaps){snaps=p.snaps;foley?.timber(false)}
   if(crashes!==p.crashes){crashes=p.crashes;foley?.timber(true)}
   if(landings!==p.landings){landings=p.landings;foley?.step(world,p,p.x,p.z,0,true,true)}
   if(p.hitCount!==hit){hit=p.hitCount;foley?.impact(p.kind==='rock')}
  }
  if(riverGain)riverGain.gain.setTargetAtTime(.32*clamp(1-bankDistance(p.x,p.z)/13,0,1)*(1-.8*world.ice(p.x,p.z)),audio.currentTime,.25)
  if(p.travel>2||p.clock>12)$('#viewer').classList.add('exploring')
  body.scale.setScalar(p.size||1)
  body.position.set(p.x,p.y,p.z);body.rotation.set(0,p.yaw,p.tilt,'YXZ')
  body.updateMatrixWorld(true)
  if(!state.planning&&!state.overview)cameraStep(p,dt)
  scenery?.(p)
  build.draw()
  relatives(p,camera)
  bear.walk(p,world.support,world.footing,scene.userData.tracks,paw)
  if(!state.paused)hunt.followMouth(p,bear.jaw)
  bear.wet(renderer,body,p)
  localEye.copy(camera.position);body.worldToLocal(localEye)
  const canopy=.81+.18*sin(p.x*1.35+p.z*.7)*cos(.9*p.z)
  bear.cast(renderer,localEye,p.yaw,canopy,p.tilt)
  update(p,body,camera,state.overview?2:state.planning?1:0)
  render(scene,body,state.cinema&&!state.planning&&!state.overview,dt)
  if(!hunt.state.lost)requestAnimationFrame(frame)
 }
 frame(performance.now())
 status.hidden=true
}
const floor=Math.floor
init().catch(err=>{console.error(err);status.textContent='Не удалось открыть лес. Для игры нужен WebGL 2.'})
