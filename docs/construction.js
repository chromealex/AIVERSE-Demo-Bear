import * as T from './three.module.min.js'
import {types,resources,range,settlement,point} from './building.js'
import {siteArt} from './shelters.js'
import {spot,denReach} from './den.js'
import {village} from './village.js'
const $=q=>document.querySelector(q)
const {PI,cos,sin,min,max}=Math
const ids=['den','wall','roof','bed','store','remove','hut']
const paths=[
 'M3 30 7 19 14 12 23 9 32 12 40 20 45 30H32v-4a8 8 0 0 0-16 0v4ZM9 19l7-1 5-4 9 2m4 3 4 5',
 'M8 32V9l3-2 2 3v22M35 32V9l2-2 3 3v22M4 13h4m5 0h22m5 0h4M4 19h4m5 0h22m5 0h4M4 25h4m5 0h22m5 0h4M4 31h40',
 'M5 32V20l11-12 26 9v15M5 20l26 8 11-11M31 28v5M12 17l23 7M15 13l23 7M14 24v7m4-6v4',
 'M4 25q3-10 20-10t20 10q-3 7-20 7T4 25ZM8 24q16 8 31 0M12 23l-4-9 10 8M23 18l3-10 3 11M33 21l8-10-3 12',
 'M5 19l19-7 19 7-19 7ZM5 19v9l19 7 19-7v-9M24 26v9M11 17l18 7M18 15l18 7M27 12l8-6m-15 6-4-6m8 6V5',
 'M7 30 29 8l5 5-22 22ZM23 14l-6-5 5-5 6 5M33 12q11 6 9 16l-7-8-5-4M7 10l5 5m23 11 5 5',
 'M3 19 24 4l21 15M8 16v19h32V16M18 35V22h12v13M32 9V4h5v9M9 21h6m-6 6h6m18-6h6m-6 6h6'
]
export function construction(scene,world,camera,canvas,p,s,game,camp,control){
 const sim=settlement(world,p,s,game,camp)
 game.village=village(world,p,s,game,camp,sim)
 const art=siteArt(scene,world,sim)
 game.carry=art.carry
 const state=control.state,viewer=$('#viewer'),panel=$('#construction'),list=$('#plans')
 const ok=$('#place'),reason=$('#reason'),labor=$('#labor'),stock=$('#stock')
 const ray=new T.Raycaster(),ndc=new T.Vector2(),hit=new T.Vector3()
 const buttons=[],counts=[]
 let aim,check,drag=null,mode=false,pulse=false
 const caption=(el,v)=>{if(el.textContent!==v)el.textContent=v}
 resources.forEach((v,i)=>{
  const b=document.createElement('button')
  b.innerHTML='<span>'+v+'</span><b></b>'
  b.ariaLabel='Искать · '+v;b.onclick=()=>seek(i)
  counts.push(b.lastChild);stock.append(b)
 })
 ids.forEach((kind,i)=>{
  const b=document.createElement('button')
  b.innerHTML='<svg viewBox="0 0 48 40" aria-hidden="true"><path d="'+paths[i]+'"/></svg><span>'+types[kind].name+'</span>'
  b.onclick=()=>choose(kind);buttons.push(b);list.append(b)
 })
 function queue(){
  const orders=sim.orders(),need=sim.total()
  const tray=$('#orders')
  tray.hidden=!orders.length
  counts.forEach((b,i)=>{
   b.textContent=sim.data.stock[i]+(orders.length?'/'+need[i]:'')
   b.parentNode.classList.toggle('short',need[i]>sim.data.stock[i])
  })
  caption($('#stockHint'),orders.length?'В запасе / нужно ещё · нажмите для поиска':'Нажмите на материал, чтобы найти его')
  caption($('#finishPlan'),'К стройке · '+orders.length)
  $('#orderList').replaceChildren(...orders.map((a,i)=>{
   const b=document.createElement('button')
   const status=a.paid?Math.floor(a.progress*100)+'%':Math.round(range(p,a.work))+' м'
   b.textContent=(i+1)+'. '+types[a.kind].name+' · '+status
   b.onclick=()=>{sim.focus=a;finishPlan()}
   return b
  }))
 }
 function finishPlan(){
  sim.seek=-1
  close()
  s.story='Идите по стрелке. У площадки доставьте материалы или начните стройку';s.storyUntil=p.clock+4
 }
 function preview(){
  check=sim.consider(aim)
  const {a,error,id}=check,d=types[a.kind]
  const recycle=id!==undefined&&id>=0
  reason.classList.toggle('bad',!!error)
  caption(reason,error||(recycle?'Разобрать · '+d.name:a.snap?'Стыкуется с заслоном':a.kind==='den'?(check.plan.roots?'Под корнями · место подходит':'Сухой склон · место подходит'):'Место свободно'))
  const cost=(recycle&&!a.paid?a.delivered:d.cost)?.map((n,i)=>n?resources[i]+' '+n:'').filter(Boolean).join('   ·   ')
  caption($('#cost'),recycle&&!a.paid&&!cost?'Материалы ещё не потрачены':a.shared?'Вернётся в общий запас':cost?(recycle?'Вернётся · ':'')+cost:a.kind==='den'?'Нужны только лапы':'')
  ok.disabled=!!error
  caption(ok,recycle?(a.progress<1?'Отменить заказ':'Разобрать'):a.kind==='den'?(check.plan&&range(p,check.plan.work)<=denReach?'Начать копку':'Разметить вход'):'В очередь')
  art.show(check)
 }
 function choose(kind){
  if(kind==='den'&&camp.site())return
  const d=types[kind]
  buttons.forEach((b,i)=>{b.setAttribute('aria-pressed',String(kind===ids[i]));b.disabled=i===0&&!!camp.site()})
  queue()
  caption($('#planInfo'),d.info)
  const turns=kind!=='remove'
  $('#leftTurn').disabled=$('#rightTurn').disabled=!turns
  const den=kind==='den'?spot(world,p):null
  const closest=kind==='remove'?sim.data.lots.filter(a=>range(a,p)<6.5).sort((a,b)=>range(a,p)-range(b,p))[0]:null
  const pos=den||closest||point(p,2.7)
  aim={kind,x:pos.x,z:pos.z,yaw:den?.yaw??p.yaw}
  if(turns&&sim.consider(aim).error){
   for(let i=1;i<=(kind==='den'?16:48);i++){
    const yaw=p.yaw+Math.ceil(i/2)*(i%2?-1:1)*PI/8
    const test={kind,...point({...p,yaw},kind==='den'?2.52:2.86+1.4*Math.floor((i-1)/16)),yaw}
    const q=sim.consider(test)
    if(!q.error){aim=test;break}
   }
  }
  if(kind==='den'&&sim.consider(aim).error){
   // The bear may be facing a finished wall. Try dry spots one step away.
   for(let i=0;i<8;i++){
    const q=point({...p,yaw:p.yaw+i*PI/4},-1.08)
    const site=spot(world,{...q,y:world.ground(q.x,q.z),yaw:p.yaw})
    if(!site)continue
    const test={kind,x:site.x,z:site.z,yaw:site.yaw}
    if(!sim.consider(test).error){aim=test;break}
   }
  }
  preview()
 }
 function view(){
  const w=canvas.clientWidth,h=canvas.clientHeight,side=h<=540?w>=560:w>760
  const center=new T.Vector3(p.x,p.y+.13,p.z)
  const radius=max(9.7,7.8*h/w),angle=1.16
  camera.fov=61;camera.aspect=w/h
  camera.setViewOffset(w,h,side?(h<=540?-128:-153):0,side?0:min(144,h*.205),w,h)
  camera.position.copy(center).addScaledVector(new T.Vector3(-cos(p.yaw)*cos(angle),sin(angle),sin(p.yaw)*cos(angle)),radius)
  camera.lookAt(center);camera.updateMatrixWorld()
 }
 function open(){
  if(s.lost||s.sleeping||state.paused||$('#book').open)return
  if(p.hunt||p.signal||p.working||p.carry||p.climb||sim.active()||s.meal>0){
   s.story='Сначала завершите действие';s.storyUntil=p.clock+2;return
  }
  control.release()
  mode=state.planning=true;panel.hidden=false;viewer.classList.add('planning')
  choose(sim.pending()?.kind||(camp.site()?'wall':'den'))
  view()
 }
 function close(){
  if(!mode)return
  state.planning=mode=false;drag=null
  panel.hidden=true;viewer.classList.remove('planning');art.show(null)
  camera.clearViewOffset();camera.fov=46;camera.updateProjectionMatrix()
  canvas.focus({preventScroll:true});canvas.blur()
 }
 function seek(i){
  sim.seek=i;close()
  s.story='Идите по стрелке. У материала нажмите «Собрать»';s.storyUntil=p.clock+4
 }
 function confirm(){
  if(!mode||ok.disabled)return
  if(!sim.commit(aim)){preview();return}
  if(aim.kind==='den')close()
  else choose(aim.kind)
 }
 function rotate(sign){if(aim.kind!=='remove'){aim.yaw+=sign*PI/8;preview()}}
 function key(code){
  if(code==='Escape'||code==='KeyV'||code==='KeyB')close()
  else if(code==='KeyQ'||code==='KeyE')rotate(code==='KeyQ'?1:-1)
  else if(code==='Enter'||code==='Space')confirm()
  else if(/^Digit[1-7]$/.test(code))choose(ids[Number(code.at(-1))-1])
  else{
   const i=['KeyW','KeyS','KeyA','KeyD','ArrowUp','ArrowDown','ArrowLeft','ArrowRight'].indexOf(code)%4
   if(i<0)return
   const q=point({...aim,yaw:p.yaw},[.32,-.32,0,0][i],[0,0,-.32,.32][i])
   if(range(q,p)<=6.75){Object.assign(aim,q);preview()}
  }
 }
 function locate(e){
  const r=canvas.getBoundingClientRect()
  ndc.set(2*(e.clientX-r.left)/r.width-1,1-2*(e.clientY-r.top)/r.height)
  ray.setFromCamera(ndc,camera)
  let t=0
  for(;t<27;t+=.08){
   ray.ray.at(t,hit)
   if(hit.y<=world.ground(hit.x,hit.z))break
  }
  if(t>=27)return
  const k=min(1,6.7/(range(p,hit)||1))
  aim.x=p.x+k*(hit.x-p.x);aim.z=p.z+k*(hit.z-p.z)
  preview()
 }
 canvas.addEventListener('pointerdown',e=>{
  if(!mode)return
  e.stopImmediatePropagation();drag=e.pointerId;canvas.setPointerCapture(drag);locate(e)
 },true)
 canvas.addEventListener('pointermove',e=>{if(mode&&drag===e.pointerId)locate(e)},true)
 canvas.addEventListener('lostpointercapture',()=>{drag=null})
 $('#leftTurn').onclick=()=>rotate(1);$('#rightTurn').onclick=()=>rotate(-1)
 ok.onclick=confirm
 $('#closePlan').onclick=close
 $('#finishPlan').onclick=()=>{sim.focus=null;finishPlan()}
 $('#buildMenu').onclick=open
 labor.onclick=()=>{pulse=true;labor.blur()}
 const town=game.village,badge=$('#village'),map=$('#hamlet'),jobs=$('#workers')
 let angle=0,zoom=1
 const center=new T.Vector3(),arm=new T.Vector3()
 function exitTown(){
  if(!state.overview)return
  state.overview=false;map.hidden=true;viewer.classList.remove('overview')
  camera.clearViewOffset();camera.fov=46;camera.updateProjectionMatrix()
  control.release()
 }
 function enterTown(){
  if(state.overview){exitTown();return}
  if(state.paused||state.planning||s.sleeping||s.lost||$('#book').open)return
  if(game.life.alert||s.food<12){
   s.story=game.life.alert?'Сначала защитите семью':'Сначала найдите еду';s.storyUntil=p.clock+3;return
  }
  if(p.climb||p.hunt||p.signal||p.swim){
   s.story='Остановитесь на суше';s.storyUntil=p.clock+3;return
  }
  if(!town.data){s.story='Сначала разметьте берлогу или поставьте постройку';s.storyUntil=p.clock+3;return}
  const v=town.data
  if(!v)return
  if(range(v,p)>12){s.story='Вернитесь в лагерь по стрелке';s.storyUntil=p.clock+3;return}
  control.release();angle=v.yaw+.88;zoom=1
  state.overview=true;map.hidden=false;viewer.classList.add('overview')
 }
 function townView(){
  const v=town.data,w=canvas.clientWidth,h=canvas.clientHeight
  const portrait=w<640&&h>540,side=portrait?0:min(144,w*.17)
  const radius=max(14.5,15*h/w)*zoom
  camera.fov=60;camera.aspect=w/h
  camera.setViewOffset(w,h,-side,portrait?min(108,h*.12):0,w,h)
  center.set(v.x,world.ground(v.x,v.z),v.z)
  camera.position.copy(center).addScaledVector(arm.set(-cos(angle)*.64,.77,sin(angle)*.64),radius)
  camera.lookAt(center);camera.updateMatrixWorld()
  caption($('#villageGoal'),town.describe())
  caption($('#townClock'),$('#season').textContent+' · Сытость '+Math.ceil(s.food)+'%')
  caption($('#villageStats'),game.life.following?'Отпустите семью для работы в лагере':game.life.paired?'Семья помогает со строительством':'Здесь может помогать ваша семья')
  caption($('#communal'),resources.map((r,i)=>r+' '+v.stock[i]).join('  ·  '))
  const team=town.team
  if(jobs.children.length!==team.length){
   jobs.replaceChildren(...team.map(()=>{
    const row=document.createElement('li')
    row.append(document.createElement('strong'),document.createElement('span'));return row
   }))
  }
  team.forEach((a,i)=>{
   const row=jobs.children[i]
   caption(row.firstChild,a.name);caption(row.lastChild,a.task||'Идёт в лагерь')
  })
  caption($('#townPause'),v.enabled?'Остановить работы':'Возобновить работы')
 }
 function status(){
  const v=town.data
  badge.hidden=!v||s.sleeping||s.lost||!!p.climb||!!p.hunt||!!p.swim
  if(v){
   const far=range(p,v)>12
   caption($('#villageName'),'Семейный лагерь')
   caption($('#villageJob'),far?Math.ceil(range(p,v))+' м':town.describe())
   const arrow=$('#toTown')
   arrow.toggleAttribute('hidden',!far)
   if(far)arrow.style.transform='rotate('+(Math.atan2(v.z-p.z,v.x-p.x)+p.yaw)+'rad)'
  }
  if(state.overview){
   if(s.lost||s.sleeping||p.hunt||game.life.alert||state.paused||s.food<12)exitTown()
   else townView()
  }
 }
 state.town=enterTown
 state.closeTown=exitTown
 state.townKey=code=>{
  if(code==='KeyQ'||code==='ArrowLeft')angle+=PI/6
  else if(code==='KeyE'||code==='ArrowRight')angle-=PI/6
  else if(code==='Equal')zoom=max(.58,zoom-.14)
  else if(code==='Minus')zoom=min(1.6,zoom+.14)
  else if(code==='Escape'||code==='KeyM'||code==='KeyV')exitTown()
 }
 badge.onclick=enterTown
 $('#townPause').onclick=()=>town.toggle()
 $('#townExit').onclick=exitTown
 let pan=null
 map.onpointerdown=e=>{
  if(e.target!==map)return
  pan={id:e.pointerId,x:e.clientX}
  map.setPointerCapture(e.pointerId)
 }
 map.onpointermove=e=>{
  if(pan?.id!==e.pointerId)return
  angle-=(e.clientX-pan.x)*.009;pan.x=e.clientX
 }
 map.onlostpointercapture=()=>{pan=null}
 map.onwheel=e=>{
  if(e.target!==map)return
  e.preventDefault();zoom=max(.58,min(1.6,zoom*Math.exp(e.deltaY*.0012)))
 }
 $('#townActions').querySelectorAll('button[data-code]').forEach(b=>b.onclick=()=>state.townKey(b.dataset.code))
 camp.onStart=()=>{control.release();sim.seek=-1}
 camp.plan=open
 state.planKey=key;state.openPlan=open
 function update(input,dt){
  if(sim.dig){input.build=true;sim.dig=false}
  if(sim.active())input.build=false
  const work=camp(p,input,dt,s)
  input.labor=!!input.labor||pulse;pulse=false
  if(state.planning)return true
  const busy=!work&&sim.update(input,dt)
  if(work)sim.benefits()
  const guide=$('#materialGuide'),icon=$('#materialDir')
  $('#buildMenu').hidden=!camp.site()
  $('#dig').classList.toggle('unavailable',!!busy)
  const block=work||p.hunt||p.signal||p.carry||p.climb||s.meal>0
  labor.hidden=!sim.action||!!block
  if(!labor.hidden)caption(labor,sim.action+(matchMedia('(pointer:coarse)').matches?'':' · G'))
  guide.hidden=!sim.message||work
  if(!guide.hidden){
   caption($('#materialLabel'),sim.message)
   icon.toggleAttribute('hidden',!sim.target||!!busy)
   if(sim.target)icon.style.transform='rotate('+(Math.atan2(sim.target.z-p.z,sim.target.x-p.x)+p.yaw)+'rad)'
  }
  if((busy||sim.seek>=0&&!camp.site())&&!work)s.shelterNote=''
  if(busy||work)input.interact=false
  return work||busy
 }
 return {update,draw:()=>{status();if(mode)view();art.update(p)}}
}
