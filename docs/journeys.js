import {pool,pond,bankDistance,meadow,elevation,hash,distance} from './world.js'
const {abs,min,max,floor,hypot,sin,cos,PI}=Math
const gap=(a,b)=>hypot(a.x-b.x,a.z-b.z)
const point=({x,z})=>({x,z})
export const skills={
 stamina:['Выносливость','Бегайте по суше',n=>'Расход сил при беге −'+n*8+'%'],
 swimming:['Плавание','Плывите по глубокой воде',n=>'Скорость в воде +'+n*8+'%'],
 strength:['Сила','Копайте, стройте и отбивайте волков',n=>'Стройка +'+n*10+'% · защита +'+(n*.2).toFixed(1).replace('.',',')+' с'],
 scent:['Обоняние','Идите по запаху добычи или ставьте метки',n=>'Чуете добычу за '+(15+n*4)+' м'],
 hunting:['Охота','Ловите рыбу и догоняйте дичь',n=>'Ширина захвата +'+n*6+'%']
}
export const thresholds=[0,25,70,145,250,400]
export const level=x=>thresholds.filter(t=>x>=t).length-1
export const trails={
 falls:{name:'Лососевый каскад',hint:'Поймайте лосося у водопада',reward:[0,4,2],skill:'hunting'},
 marsh:{name:'Камышовая топь',hint:'Пересеките озеро от берега до берега',reward:[1,0,5],skill:'swimming'},
 stag:{name:'Белый олень',hint:'Подкрадитесь к оленю и понаблюдайте за ним',reward:[2,3,0],skill:'scent'},
 ice:{name:'Ледяной грот',hint:'Найдите ледяную арку на перевале',reward:[3,2,2],skill:'strength'}
}
export const bounty=r=>trails[r.kind].reward.map((v,i)=>v?['Брёвна','Ветки','Трава'][i]+' +'+v:'').filter(Boolean).join(' · ')

// Sample the continuous terrain instead of generating hundreds of distant forest tiles.
export function destination(base,kind,n){
 const radius={falls:90,marsh:130,stag:158,ice:190}[kind]+min(5,n)*36
 const bearing=hash(n,kind.charCodeAt(0),233)/4294967296*2*PI
 const all=[]
 function candidate(q,bonus=0){
  const d=gap(base,q)
  if(d<radius*.65||d>radius*1.6)return
  const heading=((q.x-base.x)*cos(bearing)+(q.z-base.z)*sin(bearing))/d
  all.push({...point(q),score:bonus-abs(d-radius)*.12+heading*6})
 }
 if(kind==='falls'||kind==='marsh'){
  for(let i=Math.round(base.x/108)-6;i<=Math.round(base.x/108)+6;i++)
   for(let j=Math.round(base.z/82)-7;j<=Math.round(base.z/82)+7;j++)
    candidate(kind==='falls'?pool(i,j):pond(i,j))
 }else{
  for(let i=0;i<240;i++){
   const angle=bearing+i*2.4,r=radius*(.82+.36*(i%13)/12)
   const x=base.x+cos(angle)*r,z=base.z+sin(angle)*r
   if(bankDistance(x,z)<(kind==='ice'?14:6))continue
   candidate({x,z},kind==='ice'?elevation(x,z)*3+meadow(x,z)*5:meadow(x,z)*16)
  }
 }
 const q=all.sort((a,b)=>b.score-a.score)[0]
 return {kind,...point(q),n}
}

// Local hunting pressure is tied to actual catches, not the current camera or spawn cell.
export function pressure(areas,pt,fish){
 let peak=0
 for(const a of areas){
  if(a.fish!==fish)continue
  const d=gap(a,pt)
  if(d<46)peak=max(peak,a.load*min(1,(46-d)/19))
 }
 return peak
}
function disturb(areas,p,fish){
 let a=areas.find(q=>q.fish===fish&&gap(q,p)<26)
 if(!a){
  if(areas.length>=32)areas.splice(areas.indexOf(areas.reduce((x,y)=>x.load<y.load?x:y)),1)
  a={...point(p),fish,load:0}
  areas.push(a)
 }
 a.load=min(5,a.load+1)
 return a
}
export function journeys(world,p,s,calendar,game,say){
 const l=game.life
 const atlas=l.atlas??={counts:{},sites:[],areas:[],year:l.winters}
 const practice=l.practice??={}
 const levels={}
 for(const key in skills)levels[key]=level(practice[key]??=0)
 s.skills=levels;s.areas=atlas.areas
 let travel=p.travel,fish=s.fish,meat=s.game,marks=l.marks.length,strokes=p.scoops||0
 let tracking=false,waypoint=null
 const home=()=>calendar.calendar.home?.work||l.settlement?.village||l.familyBase
 const huts=()=>l.settlement?.lots.filter(a=>a.kind==='hut'&&a.progress===1)||[]
 function train(key,value){
  if(!value||levels[key]===5)return
  practice[key]=min(400,practice[key]+value)
  if(level(practice[key])>levels[key]){
   levels[key]++
   say(skills[key][0]+' · уровень '+levels[key],true)
  }
 }
 function options(){
  return Object.keys(trails).map(kind=>{
   let n=atlas.counts[kind]||0,q
   for(let i=0;i<12;i++){
    q=destination(home(),kind,n++)
    if(!atlas.sites.some(a=>gap(a,q)<24))break
   }
   return q
  })
 }
 function start(q){
  if(atlas.trip||s.lost||s.sleeping||l.alert)return false
  atlas.trip={...q,origin:point(home()),stage:0,side:p.x<q.x?-1:1}
  tracking=false;waypoint=null
  s.started=game.dirty=true
  say('В путь · '+trails[q.kind].name,true)
  return true
 }
 function cancel(){
  if(!atlas.trip)return
  delete atlas.trip
  s.tripFish=false;game.dirty=true
  say('Маршрут отменён')
 }
 function track(){
  tracking=!tracking;waypoint=null
 }
 function navigate(a){
  waypoint=a;tracking=false
 }
 function discover(q){
  q.back=true
  if(q.animal)q.animal.speed=0
  s.tripFish=false
  say(trails[q.kind].name+' · возвращайтесь к началу маршрута',true)
 }
 function complete(q){
  const d=trails[q.kind]
  atlas.counts[q.kind]=(atlas.counts[q.kind]||0)+1
  atlas.sites.unshift({kind:q.kind,...point(q),yaw:q.yaw})
  atlas.sites.length=min(24,atlas.sites.length)
  if(l.settlement)d.reward.forEach((v,i)=>l.settlement.stock[i]+=v)
  train(d.skill,20)
  delete atlas.trip
  say('Экспедиция завершена · '+bounty(q),true)
 }
 function clearing(q){
  let best=-Infinity,spot=point(q)
  for(let i=0;i<50;i++){
   const x=q.x+sin(2.4*i)*i*.25,z=q.z+cos(2.4*i)*i*.25
   if(bankDistance(x,z)<3)continue
   let score=4
   for(const ob of world.near(x,z))score=min(score,distance(ob,x,z))
   if(score>best){best=score;spot={x,z}}
   if(best>3)break
  }
  return spot
 }
 function watch(q,dt){
  const a=q.animal??={...point(q),yaw:0,phase:0,hold:0}
  const d=gap(a,p),bolt=d<13&&p.run>.25
  const angle=bolt?Math.atan2(a.z-p.z,p.x-a.x)+PI:Math.atan2(a.z-p.z,p.x-a.x)
  a.yaw+=Math.atan2(sin(angle-a.yaw),cos(angle-a.yaw))*min(1,dt*4)
  a.speed=0
  if(bolt&&gap(a,q)<14){
   const x=a.x+cos(angle)*dt*4,z=a.z-sin(angle)*dt*4
   if(bankDistance(x,z)>.5&&world.near(x,z).every(o=>distance(o,x,z)>.49)){
    a.x=x;a.z=z;a.phase+=dt*12;a.speed=1
   }
  }
  a.hold=d<=10&&!bolt&&abs(p.speed)<.25&&!p.hunt?a.hold+dt:0
  if(a.hold>=3)discover(q)
 }
 function advance(q,dt,caught){
  if(q.back){
   if(gap(p,q.origin)<5)complete(q)
   return
  }
  if(gap(q,p)>55)return
  q.side??=q.origin.x<q.x?-1:1
  if(!q.placed){
   if(q.kind==='stag'||q.kind==='ice')Object.assign(q,clearing(q))
   q.yaw=Math.atan2(q.origin.z-q.z,q.x-q.origin.x)
   q.placed=game.dirty=true
  }
  if(q.kind==='falls'){
   s.tripFish=gap(q,p)<9
   if(s.tripFish&&caught)discover(q)
  }else if(q.kind==='marsh'){
   // An ice crossing also counts. The middle checkpoint prevents walking round the bank.
   const edge={x:q.x+q.side*(q.stage===0?10:-10),z:q.z}
   if(q.stage===1){
    if(gap(p,q)<4&&bankDistance(p.x,p.z)<-2)q.stage=2
   }else if(gap(p,edge)<4){
    if(q.stage===2)discover(q)
    else q.stage=1
   }
  }else if(q.kind==='stag')watch(q,dt)
  else if(gap(q,p)<2.6)discover(q)
 }
 function route(q){
  if(q.back)return ['Вернитесь за наградой',q.origin]
  if(q.kind==='marsh')return [
   ['К первому берегу',{x:q.x+10*q.side,z:q.z}],
   ['К середине озера',q],
   ['На другой берег',{x:q.x-10*q.side,z:q.z}]
  ][q.stage]
  if(q.kind==='stag'&&q.animal){
   if(gap(p,q.animal)<10)return [p.run>.25?'Перейдите на шаг':'Замрите · '+Math.ceil(3-q.animal.hold)+' с',q.animal]
   return ['Подойдите шагом',q.animal]
  }
  return [trails[q.kind].hint,q]
 }
 function guide(){
  if(l.alert)return
  if(waypoint&&(!huts().includes(waypoint)||gap(waypoint.work,p)<3))waypoint=null
  if(waypoint){
   game.title='Стоянка';game.task='К запасам';game.target=waypoint.work
  }else if(tracking){
   game.title='По следу'
   const wild=s.scent
   const area=s.areas.find(a=>!a.fish&&a.load>=2&&gap(p,a)<37)
   game.target=wild||null
   game.task=wild?.name||'Ищите следы · радиус '+(15+4*levels.scent)+' м'
   if(!wild&&area){
    const t=Math.atan2(p.z-area.z,p.x-area.x)
    game.task='Звери ушли'
    game.target={x:area.x+cos(t)*56,z:area.z+sin(t)*56}
   }
  }else if(atlas.trip){
   game.title=trails[atlas.trip.kind].name
   const [task,target]=route(atlas.trip)
   game.task=task;game.target=target
  }
 }
 function step(dt){
  if(s.preview||s.lost||s.sleeping)return
  const moved=max(0,min(p.travel-travel,dt*6))
  travel=p.travel
  if(atlas.year!==l.winters){
   atlas.areas.length=0;atlas.year=l.winters
  }
  if(s.started)for(let i=atlas.areas.length-1;i>=0;i--){
   if((atlas.areas[i].load-=dt/70)<=0)atlas.areas.splice(i,1)
  }
  if(p.swim||moved&&!p.onIce&&!p.climb&&p.y<world.level(p.x,p.z)-.4)train('swimming',moved*.86)
  else if(p.run>.5&&!p.climb)train('stamina',moved*.14)
  if(tracking&&s.scent)train('scent',moved*.42)
  if(l.marks.length>marks)train('scent',12)
  marks=l.marks.length
  if((p.scoops||0)>strokes)train('strength',(p.scoops-strokes)*1.5)
  strokes=p.scoops||0
  const caught=s.fish>fish
  if(caught||s.game>meat){
   const area=disturb(atlas.areas,p,caught)
   if(area.load>=2&&area.load<3)say(caught?'Косяк редеет · смените место ловли':'Звери уходят из угодий · включите обоняние')
   train('hunting',10)
   fish=s.fish;meat=s.game
  }
  p.swimming=levels.swimming
  s.tripFish=false
  if(atlas.trip&&s.started&&!l.alert)advance(atlas.trip,dt,caught)
 }
 return {atlas,practice,levels,step,guide,train,options,start,cancel,route,track,navigate,huts,home,
  get tracking(){return tracking},get waypoint(){return waypoint}}
}
