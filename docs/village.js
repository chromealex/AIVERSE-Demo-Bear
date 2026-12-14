import {move} from './dynasty.js'
import {bankDistance,distance} from './world.js'
import {blueprint,types,range,point,supplies} from './building.js'
import {spot} from './den.js'
const {cos,sin,atan2,PI,min,max,floor}=Math
const plan=['bed','store','wall','roof']
const load=[2,4,4]
const cargo=['брёвна','ветки','траву']
const duration={hut:14,wall:6,roof:9,bed:5,store:6}
const full=[10,14,12]
const dry=(w,q)=>bankDistance(q.x,q.z)>.1&&w.near(q.x,q.z).every(o=>o.type==='stump'||distance(o,q.x,q.z)>.45)
const direction=(a,b)=>atan2(a.z-b.z,b.x-a.x)

// Find a clear detour around trunks and finished buildings when a direct walk stalls.
function detour(w,a,end){
 const open=[{x:a.x,z:a.z,i:0,j:0,g:0,f:0}],seen=new Set([0])
 let best=open[0],distanceLeft=range(a,end)
 for(let n=0;n<280&&open.length;n++){
  let id=0
  for(let i=1;i<open.length;i++)if(open[i].f<open[id].f)id=i
  const u=open.splice(id,1)[0],d=range(u,end)
  if(d<distanceLeft){best=u;distanceLeft=d}
  if(d<.95)break
  for(const [x,z] of [[1,0],[-1,0],[0,1],[0,-1],[1,1],[1,-1],[-1,1],[-1,-1]]){
   const i=u.i+x,j=u.j+z,key=i*1024+j
   if(seen.has(key))continue
   seen.add(key)
   const q={i,j,x:a.x+.72*i,z:a.z+.72*j,prev:u,g:u.g+(x*z?1.02:.72)}
   if(!dry(w,q))continue
   q.f=q.g+1.23*range(q,end);open.push(q)
  }
 }
 const path=[]
 while(best.prev){path.unshift({x:best.x,z:best.z});best=best.prev}
 return path
}

export function village(world,p,s,game,camp,sim){
 const {data}=sim,l=game.life
 const crew=[game.partner,...game.family]
 const places=new WeakMap()
 let v=data.village,site=null,forest=[],nextScan=0,nextPlot=0,lastYear=-1
 // Older camps stored three neighbours and a partner by slot. Keep only the family.
 if(v?.people){
  if(l.paired&&v.people[3])l.partner??=v.people[3]
  for(const a of v.people.slice(0,3))if(a?.haul!=null)v.stock[a.haul]+=load[a.haul]
  delete v.people
  v.next=0
 }
 const api={get data(){return v},team:[],found,step,toggle,describe}
 function report(message){
  l.logs.unshift(message);l.logs.length=min(l.logs.length,16)
  game.dirty=true
  if(!l.alert){s.story=message;s.storyUntil=p.clock+4}
 }
 function found(center=camp.site()?.work||p){
  if(v)return
  if(bankDistance(center.x,center.z)<.45||p.climb||p.swim){
   s.story='Выйдите на сухую поляну';s.storyUntil=p.clock+3;return
  }
  const reserve=camp.site()||spot(world,{...center,y:world.ground(center.x,center.z),yaw:p.yaw})
  v=data.village={x:center.x,z:center.z,yaw:p.yaw,stock:[0,0,0],next:0,enabled:true,
   reserve:reserve?{x:reserve.x,z:reserve.z,work:reserve.work,grass:reserve.grass,progress:0}:null}
  s.started=true
  report('Здесь будет семейный лагерь')
 }
 function toggle(){
  if(!v){found();return}
  v.enabled=!v.enabled;game.dirty=true
 }
 function assignPlot(){
  while(v.next<plan.length&&data.lots.some(a=>a.kind===plan[v.next]))v.next++
  const kind=plan[v.next]
  if(!kind)return
  const home=camp.site()||v.reserve
  // Face each structure toward the family clearing.
  for(let i=0;i<128;i++){
   const yaw=v.yaw+1.4+v.next*2.4+i*2.4,r=4.9+(i%7)*.81+floor(i/42)*1.9
   const aim={...point({...v,yaw},r),kind,yaw}
   if(range(aim,p)<2.65||data.lots.some(b=>range(aim,b)<3.35||range(aim,b.work)<2))continue
   if(home&&(range(aim,home)<3.6||range(aim,home.grass)<2.3))continue
   const local={...point(aim,-3.3),yaw}
   const check=blueprint(world,local,{lots:data.lots,stock:full},home,aim)
   if(check.error||range(check.a.work,v)>r-.6)continue
   const a=check.a
   if(v.reserve&&range(a.work,v.reserve)<1.9)continue
   a.shared=true;v.next++;a.paid=false
   data.lots.push(a);game.dirty=true
   return a
  }
 }
 function describe(){
  if(!v)return 'Семейный лагерь'
  if(l.following)return 'Семья в походе'
  if(!v.enabled)return 'Стройка на паузе'
  if(site?.blocked)return 'Освободите площадку'
  if(camp.activity()==='dig')return 'Копка · '+floor(camp.site().progress*100)+'%'
  if(camp.activity()==='line')return 'Подстилка'
  const a=sim.funded()||site||sim.pending()
  if(a&&a.progress<1)return types[a.kind].name+' · '+(!a.paid?'сбор':floor(a.progress*100)+'%')
  return 'Готово построек · '+data.lots.filter(a=>a.progress===1).length
 }
 function reset(a){
  a.dig=a.rake=a.noseDown=0;a.onDuty=false;a.carry=false
 }
 function walk(a,q,dt,stop=.34){
  const gap=range(a,q)
  if(!a.goal||range(a.goal,q)>.4){
   a.goal={x:q.x,z:q.z};a.path=[];a.testIn=1.5;a.before=gap
  }
  if(gap>stop+.24&&(a.testIn-=dt)<0){
   if(a.before-gap<.26)a.path=detour(world,a,q)
   a.before=gap;a.testIn=1.5
  }
  while(a.path.length&&range(a,a.path[0])<.37)a.path.shift()
  const waypoint=a.path[0]
  move(world,a,waypoint||q,a.haul!=null?2.05:2.55,dt,waypoint?.05:stop)
  return gap<stop+.23
 }
 function labor(a,target,dt){
  const yaw=direction(a,target),turn=yaw-a.yaw
  a.yaw+=atan2(sin(turn),cos(turn))*min(1,dt*7)
  a.rake=a.clock*6.6;a.dig=.77;a.noseDown=.47+.14*cos(a.rake*2)
 }
 function workPlaces(target){
  if(places.has(target))return places.get(target)
  const d=types[target.kind||'den'],base={...target.work,yaw:target.work.yaw??target.yaw}
  const slots=[base]
  // Distribute helpers around the sides, leaving the player's approach open.
  for(const angle of [1.57,-1.57,PI,.78,-.78,2.36,-2.36,1.14,-1.14]){
   const radius=1.17+Math.hypot(d.depth*cos(angle),d.width*sin(angle))
   const q=point({...target,yaw:base.yaw+angle},-radius)
   if(slots.some(o=>range(o,q)<1.53)||!dry(world,q))continue
   const rear=point({...q,yaw:direction(q,target)},-.73)
   if(!dry(world,rear))continue
   slots.push(q)
   if(slots.length===5)break
  }
  places.set(target,slots)
  return slots
 }
 function step(dt,called){
  camp.help=0
  if(!v&&s.started&&camp.site()&&!p.climb&&!p.swim)found(camp.site().work)
  if(!v)return
  const rest=s.sleeping||!v.enabled||s.lost
  const familyBusy=l.alert||called
  const helpers=crew.filter((a,i)=>{
   if(!a.active||a===game.partner&&(!l.paired||l.greeting))return false
   reset(a)
   const mother=a.role==='mother'
   a.name=mother?'Мама':a===game.partner?'Пара':l.cubs[i-1]
   if(rest||familyBusy||a.tree||mother&&l.age>=2||a.role==='cub'&&l.grown){
    a.node=null
    return false
   }
   a.onDuty=true;return true
  })
  // Family members take the first shifts. Cubs can rake bedding and haul light bundles.
  helpers.sort((a,b)=>Number(b.role==='cub')-Number(a.role==='cub')||
   Number(b.role==='mother'||b.role==='partner')-Number(a.role==='mother'||a.role==='partner'))
  api.team=helpers
  if(!helpers.length)return
  if(l.paired){
   site=data.lots.find(a=>a.shared&&a.progress<1)
   if(camp.calendar.home&&!site&&p.clock>=nextPlot&&v.next<plan.length){
    site=assignPlot();nextPlot=p.clock+4
   }
   if(lastYear!==l.winters||p.clock>=nextScan){
    lastYear=l.winters;nextScan=p.clock+5
    if(camp.calendar.home&&v.next<plan.length||site)forest=supplies(world,v,data.used,3)
    else forest=[]
   }
   if(site&&!site.paid){
    const cost=types[site.kind].cost
    if(cost.every((n,i)=>n<=v.stock[i])){
     cost.forEach((n,i)=>v.stock[i]-=n)
     site.paid=true;game.dirty=true
    }
   }
  }
  const pending=sim.funded(),den=camp.site()
  const digging=den&&['dig','line'].includes(camp.activity())
  const want=site&&!site.paid?types[site.kind].cost:[0,0,0]
  const booked=new Set(),incoming=[0,0,0]
  const reserve=want.slice()
  for(const kind of plan.slice(v.next,v.next+2))types[kind].cost.forEach((n,i)=>reserve[i]+=n)
  for(const a of helpers){
   if(a.node&&(p.clock>a.deadline||data.used[a.node.id]||a.node.id===sim.target?.id||a.node.year!==l.winters))a.node=null
   if(a.haul!=null)incoming[a.haul]+=load[a.haul]
   if(a.node){booked.add(a.node.id);incoming[a.node.kind]+=load[a.node.kind]}
  }
  let assigned=0,builders=0
  for(const [index,a] of helpers.entries()){
   const young=a.role==='cub'&&!l.grown
   const companion=a.role==='mother'||young
   const scale=young?.46:1
   const nearby=target=>range(target,v)<17&&(!companion||range(target,v)<9)
   const target=digging&&nearby(den)?den:pending&&nearby(pending)?pending:null
   const shift=target&&workPlaces(target)[assigned+1]
   const slot=site?.paid&&site.progress<1&&nearby(site)&&workPlaces(site)[builders]
   const idle=()=>{
    const shift=floor(p.clock/10)+index
    const yaw=v.yaw+index*2.4+shift*.7
    a.task='Обходит лагерь'
    if(walk(a,point({...v,yaw},2.4+(index%3)*.65),dt,.65)){
     a.task=shift%2?'Ищет ягоды':'Отдыхает'
     a.noseDown=shift%2?.54+.23*sin(a.clock*3):.12
    }
   }
   if(a.haul!=null){
    const kind=a.haul
    a.carry=true;a.task='Несёт '+cargo[kind]
    const dest=site&&!site.paid&&(!companion||range(site,v)<8)?site.work:v
    if(walk(a,dest,dt,1.03)){
     v.stock[kind]+=load[kind];a.haul=null;a.carry=false;game.dirty=true
    }
   }else if(shift&&assigned<3){
    assigned++
    a.task=target===den?'Помогает у берлоги':'Помогает вам'
    if(walk(a,shift,dt,.16)){
     labor(a,target,dt)
     if(target===den)camp.help+=.52*scale
     else sim.help(target,dt*scale*.165)
    }
   }else if(slot&&builders<4){
    builders++
    a.task='Строит · '+types[site.kind].name
    if(walk(a,slot,dt,.16)){
     labor(a,site,dt)
     sim.help(site,dt*scale/duration[site.kind])
     if(site.progress===1){
      report('Построено в лагере · '+types[site.kind].name)
      nextPlot=p.clock+2;nextScan=0
     }
    }
   }else{
    if(!a.node){
     const score=q=>range(a,q)+range(q,v)*.38-(want[q.kind]>v.stock[q.kind]+incoming[q.kind]?60:0)
     let best=Infinity
     for(const q of forest){
      if(data.used[q.id]||booked.has(q.id)||sim.target?.id===q.id||v.stock[q.kind]+incoming[q.kind]>=reserve[q.kind])continue
      if(companion&&(range(q,v)>7.8||young&&q.kind===0))continue
      const value=score(q)
      if(value<best){best=value;a.node={...q,year:l.winters}}
     }
     if(a.node){
      booked.add(a.node.id);incoming[a.node.kind]+=load[a.node.kind]
      a.harvest=0;a.deadline=p.clock+25
     }
    }
    const node=a.node
    if(!node)idle()
    else if(p.clock>a.deadline||companion&&range(node,v)>9){
     a.node=null;idle()
    }else{
     a.task='Ищет '+cargo[node.kind]
     if(walk(a,node,dt,.78*a.size)){
      labor(a,node,dt);a.task='Собирает '+cargo[node.kind]
      if((a.harvest+=dt)>1.24){
       if(sim.collect(node))a.haul=node.kind
       a.node=null
      }
     }
    }
   }
  }
 }
 return api
}
