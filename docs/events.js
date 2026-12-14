import {bankDistance,distance as clearance,hash,riverIndex,riverX,smooth} from './world.js'
const {cos,sin,min,max,hypot,floor,PI}=Math
const distance=(a,b)=>hypot(a.x-b.x,a.z-b.z)

export const incidents={
 flood:{name:'Наводнение',tip:'Вода затопит низкие берега. Ищите возвышенность и обходите глубокие места.',end:'Вода вернулась в русло'},
 fire:{name:'Лесной пожар',tip:'Огонь распространяется по сухой земле. Уходите к воде и держите медвежат рядом.',end:'Пожар погас'},
 pack:{name:'Волчья стая',tip:'Волки готовят бросок. Зарычите в радиусе 6 м или отойдите с пути. Навес защищает семью.',end:'Волки отступили'},
 salmon:{name:'Ход лосося',tip:'Косяки идут вверх по реке. Ловите лосося у перекатов и водопадов. Улов даёт больше сытости.',end:'Косяки лосося ушли вверх по реке'}
}
const years=['Неурожайный год','Миграция стад','Засуха','Ранний мороз']
const choices=[['salmon','flood','fire','pack'],['pack'],['flood','salmon','pack'],['fire','pack','salmon','flood']]

// The sequence, countdown, active fire origin and pack positions are all
// kept in the normal family save. Pausing or reopening cannot reroll a hazard.
export function nature(world,p,s,cal,game,helpers){
 const {say,clearing,move,actor,start}=helpers
 const l=game.life
 const n=l.nature??={seed:floor(Math.random()*4294967296),draw:0,bag:[],year:-1}
 const roll=()=>hash(n.seed,n.draw++,932)/4294967296
 const dry=a=>bankDistance(a.x,a.z)>.5
 function newYear(){
  n.year=l.winters
  if(!n.year)n.outlook='Тихий год'
  else{
   // Draw without replacement. A poor harvest is possible each spring.
   if(!n.years?.length)n.years=years.slice()
   n.outlook=n.years.splice(floor(roll()*n.years.length),1)[0]
  }
 }
 if(n.year!==l.winters)newYear()
 n.wait??=32+roll()*20
 function end(message){
  if(l.alert==='pack')l.alert=''
  n.active=null;n.wait=65+roll()*49
  if(message)say(message,true)
 }
 function begin(){
  const slot=cal.index
  const remaining=cal.remaining(s)
  const beforeSnow=slot===0?remaining-min(60,cal.length(s)*.32)*cal.secondsPerTick(s):remaining
  const eligible=choices[slot].filter(kind=>{
   if(kind==='pack')return l.paired&&dry(p)&&!p.swim&&remaining>52&&n.last!=='pack'
   if(beforeSnow<64||slot===2&&cal.elapsed<21)return false
   if(kind==='fire')return dry(p)&&bankDistance(p.x,p.z)>4&&l.age>=2
   return true
  })
  if(!eligible.length){n.wait=9;return}
  let available=eligible.filter(k=>!n.bag.includes(k))
  if(!available.length){
   n.bag=[]
   available=eligible.filter(k=>k!==n.last)
   if(!available.length)available=eligible
  }
  const kind=available[floor(roll()*available.length)]
  const e={kind,elapsed:0,season:slot,duration:min(kind==='pack'?48:beforeSnow-2,76+roll()*29)}
  if(kind==='fire'){
   const q=clearing(world,p,p.yaw+(roll()-.5)*1.5,10)
   if(distance(p,q)<7||bankDistance(q.x,q.z)<2){n.wait=7;return}
   e.x=q.x;e.z=q.z
  }
  if(kind==='pack'){
   e.wolves=[]
   const angle=p.yaw+roll()*PI
   for(let i=0;i<3;i++){
    const q=clearing(world,p,angle+i*2.094,12+i*2)
    if(distance(q,p)<9||e.wolves.some(w=>distance(w,q)<3)){n.wait=8;return}
    const a=actor()
    start(a,'wolf',q,.74,.7)
    a.yaw=Math.atan2(q.z-p.z,p.x-q.x)
    a.y=world.footing(q.x,q.z)
    e.wolves.push(a)
   }
   l.alert='pack'
  }
  n.bag.push(kind);n.last=kind;n.active=e
  say(incidents[kind].name+'. '+incidents[kind].tip.split('.')[0],true)
 }
 // A wolf commits to one point before springing. A moving target can
 // dodge and a roar can interrupt the wind-up. Never bite through a wall.
 function wolf(a,goal,dt,i=0){
  const cub=goal!==p
  const gap=distance(a,goal)
  const safe=!dry(goal)||goal.swim||goal.onBark||goal.climb?.tree&&goal.tilt>.9
  if(safe||a.flee||s.sleeping||s.lost||!s.started){
   a.attack=null
   move(world,a,a,0,dt)
   return
  }
  a.rest=max(0,(a.rest||0)-dt)
  if(!a.attack&&a.rest>1.75){
   const f=Math.atan2(goal.z-a.z,a.x-goal.x)+.45*(i===1?-1:1)
   move(world,a,{x:goal.x+cos(f)*4.2,z:goal.z-sin(f)*4.2},3.8,dt)
   return
  }
  if(!a.attack&&gap<3.45&&!a.rest){
   a.attack={x:goal.x,z:goal.z,elapsed:0,wind:1.04+i*.32,cub}
  }
  const b=a.attack
  if(!b){
   const f=Math.atan2(a.z-goal.z,a.x-goal.x)+(i===1?-.7:.7)
   const arc=gap>4?1.35:0
   move(world,a,{x:goal.x+cos(f)*arc,z:goal.z+sin(f)*arc},gap>6?3.65:2.55,dt,2.1)
   return
  }
  b.elapsed+=dt
  const t=b.elapsed-b.wind
  if(t<0){
   move(world,a,a,0,dt)
   a.yaw=Math.atan2(a.z-b.z,b.x-a.x)
   if(!game.warning||game.warning.time> -t)game.warning={time:-t,cub:b.cub,wolf:a}
   return
  }
  move(world,a,b,7.8,dt,cub?.68:1,6)
  if(t<.44)return
  a.attack=null
  a.rest=2.95+i*.17
  const range=distance(a,goal)
  if(b.cub!==cub||range>(cub?1.22:1.66)||distance(goal,b)>1.35||p.roar>.25)return
  for(const ob of world.near(a.x,a.z)){
   for(const k of [.25,.5,.75])if(clearance(ob,a.x+(goal.x-a.x)*k,a.z+(goal.z-a.z)*k)<.09)return
  }
  const loss=Math.ceil((cub?7:5)*(s.protected?.3:1))
  if(cub)l.care=max(0,l.care-loss)
  else{
   s.food=max(0,s.food-loss)
   p.impact=1;p.force=.68;p.kind='wolf'
   p.side=(a.x-p.x)*sin(p.yaw)+(a.z-p.z)*cos(p.yaw)>0?1:-1
   p.front=(a.x-p.x)*cos(p.yaw)-(a.z-p.z)*sin(p.yaw)>0?1:-1
  }
  game.bite={until:p.clock+1.25,text:(cub?'Медвежонок ранен · −'+loss+' сил':'Укус волка · −'+loss+'% сытости')}
  game.sound='bite'
 }
 function pack(e,dt){
  const cubs=l.born&&!l.grown
  let nearest=null
  e.wolves.forEach((a,i)=>{
   if(!a.active)return
   if(a.flee){
    if(stagger(a,dt))return
    const ang=Math.atan2(p.z-a.z,a.x-p.x)
    move(world,a,{x:a.x+cos(ang)*8,z:a.z-sin(ang)*8},4.45,dt)
    if(distance(a,p)>24||e.elapsed>a.flee)a.active=false
    return
   }
   const cub=cubs&&i>0&&game.family[i-1].active&&distance(game.family[i-1],p)<12?game.family[i-1]:null
   if(distance(a,p)>28&&(!cub||distance(a,cub)>24)){
    a.flee=e.elapsed+.1;a.attack=null;return
   }
   wolf(a,cub||p,dt,i)
   if(!nearest||distance(p,a)<distance(p,nearest))nearest=a
  })
  game.threat=nearest
  if(!e.wolves.some(a=>a.active))end('Стая ушла. Семья в безопасности')
 }
 // Recoil is integrated before flight for both solitary wolves and the pack.
 function stagger(a,dt){
  const hit=a.stagger
  if(!hit)return false
  const t=hit.t
  hit.t=min(1,t+dt/.48)
  const d=1.12*((1-t)**3-(1-hit.t)**3)
  const x=a.x+d*hit.dx,z=a.z+d*hit.dz
  if(!world.near(x,z).some(o=>clearance(o,x,z)<.32)){
   a.x=x;a.z=z
  }
  move(world,a,a,0,dt)
  if(hit.t>=1)a.stagger=null
  return true
 }
 function repel(a,side){
  a.attack=null
  a.flee=(l.alert==='pack'?n.active.elapsed:p.clock)+5
  l.repelled++
  if(side){
   const angle=Math.atan2(p.z-a.z,a.x-p.x)+.33*side
   a.stagger={t:0,dx:cos(angle),dz:-sin(angle),side}
  }
 }
 function swat(a,side){
  repel(a,side)
  if(l.alert==='wolf')l.alert=''
  const left=l.alert==='pack'?n.active.wolves.filter(w=>w.active&&!w.flee).length:0
  if(!left&&l.born&&!l.grown)l.guarded=true
  say(left?'Волк отбит · осталось '+left:'Волк отбит · семья в безопасности')
  game.dirty=true
 }
 function roar(){
  const e=n.active
  if(e?.kind!=='pack')return
  for(const a of e.wolves)if(!a.flee&&distance(a,p)<=6.4){
   repel(a,0)
  }
  const left=e.wolves.filter(a=>!a.flee).length
  if(!left){
   if(l.born&&!l.grown)l.guarded=true
   say('Вы прогнали стаю')
  }else say('Осталось волков · '+left)
 }
 function update(dt){
  game.threat=null;game.fire=null;game.warning=null
  if(game.bite&&p.clock>=game.bite.until)game.bite=null
  if(n.year!==l.winters){
   newYear()
   if(n.active)end()
   n.wait=32+roll()*20
  }
  if(n.active&&n.active.season!==cal.index)end()
  const playing=s.started&&!s.sleeping&&!s.lost&&!s.preview
  if(!n.active&&playing&&dt>0){
   n.wait=max(0,n.wait-dt)
   if(!n.wait&&!l.alert&&!p.signal&&!p.hunt&&!p.working&&!p.climb&&!p.meeting)begin()
  }
  const e=n.active
  if(e?.kind==='pack'&&l.alert!=='pack')end()
  else if(e&&playing){
   e.elapsed+=dt
   if(e.elapsed>=e.duration)end(incidents[e.kind].end)
   else if(e.kind==='pack')pack(e,dt)
  }
  const active=n.active,kind=active?.kind
  const t=active?.elapsed||0,left=active?active.duration-t:0
  game.incident=active
  game.event=n.outlook
  s.scarce=n.outlook==='Неурожайный год'
  s.salmonRun=kind==='salmon'
  world.surge.value=kind==='flood'?.42*smooth(0,20,t)*smooth(0,23,left):0
  p.surge=world.surge.value
  if(kind==='fire'){
   const radius=(1.15+8.8*smooth(0,48,t))*smooth(0,15,left)
   game.fire={x:active.x,z:active.z,radius}
   if(playing&&distance(p,active)<radius&&bankDistance(p.x,p.z)>0){
    s.food=max(0,s.food-1.65*dt)
   }
   if(playing&&l.born&&!l.grown&&game.family.some(a=>a.active&&distance(a,active)<radius&&bankDistance(a.x,a.z)>0)){
    l.care=max(0,l.care-.64*dt)
   }
  }
  s.blaze=game.fire
  if(kind==='salmon'||kind==='flood'){
   game.stream={x:riverX(riverIndex(p.x,p.z),p.z),z:p.z}
  }else game.stream=null
 }
 return {update,roar,wolf,swat,stagger}
}