import {shape,distance,bankDistance,randomSeed,hash,smooth} from './world.js'
import {spot,approach,denReach} from './den.js'
const {cos,sin,abs,min,max,hypot,floor,PI}=Math
export const types={
 den:{name:'Берлога',cost:[0,0,0],depth:1.28,width:1.37,info:'Зимовка семьи. Выкопайте нору и устелите дно сухой травой.'},
 wall:{name:'Заслон',cost:[2,1,0],depth:.23,width:1.33,h:1.06,info:'Защищает от ветра. В радиусе 9 м от берлоги экономит 4% сытости за зиму.'},
 roof:{name:'Навес',cost:[3,4,1],depth:.87,width:1.31,h:1.46,info:'В пределах 5 м волк отнимает на 70% меньше сил у медвежат.'},
 bed:{name:'Лежанка',cost:[0,2,3],depth:.67,width:.96,h:.16,info:'Стоя на лежанке, семья голодает вдвое медленнее. У берлоги экономит ещё 3% сытости.'},
 store:{name:'Тайник',cost:[1,2,1],depth:.6,width:.73,h:.6,info:'Сохраняет до 40% лишней сытости от добычи в радиусе 35 м. Подойдите, чтобы поесть.'},
 hut:{name:'Стоянка',cost:[2,2,1],depth:1.04,width:1.26,h:1.95,info:'Запас еды до 40% и отдых у входа. Укажите стоянку в журнале, чтобы найти дорогу назад.'},
 remove:{name:'Разобрать',info:'Укажите постройку. Материалы вернутся в запас. Семейная берлога останется на месте.'}
}
export const resources=['Брёвна','Ветки','Трава']
export const range=(a,b)=>hypot(a.x-b.x,a.z-b.z)
export function point(a,u,v=0){
 return {x:a.x+cos(a.yaw)*u+sin(a.yaw)*v,z:a.z-sin(a.yaw)*u+cos(a.yaw)*v}
}
export function geometryOf(a){
 const d=types[a.kind]
 return {type:'structure',x:a.x,z:a.z,y:a.y,r:d.depth,h:d.h,half:max(0,d.width-d.depth),
  dx:sin(a.yaw),dz:cos(a.yaw)}
}
function intersects(a,b,margin){
 // Separating axes of the two oriented footprints.
 for(const turn of [a.yaw,b.yaw]){
  const extent=o=>types[o.kind].depth*abs(cos(turn-o.yaw))+types[o.kind].width*abs(sin(turn-o.yaw))
  const span=o=>types[o.kind].width*abs(cos(turn-o.yaw))+types[o.kind].depth*abs(sin(turn-o.yaw))
  const x=b.x-a.x,z=b.z-a.z
  if(abs(x*cos(turn)-z*sin(turn))>=extent(a)+extent(b)+margin||
     abs(x*sin(turn)+z*cos(turn))>=span(a)+span(b)+margin)return false
 }
 return true
}
function blocksWork(a,work){
 if(a.kind==='bed')return false
 const ob=geometryOf(a)
 return shape.some(([f,r])=>{
  const q=point(work,f)
  return distance(ob,q.x,q.z)<r+.08
 })
}
function entrance(world,lots,a){
 const u=types[a.kind].depth+1.32
 for(const sign of [-1,1]){
  const work=point(a,sign*u)
  work.yaw=a.yaw+(sign>0?PI:0)
  const c=cos(work.yaw),s=sin(work.yaw)
  if(bankDistance(work.x,work.z)<.15)continue
  if(world.near(work.x,work.z).some(o=>shape.some(([f,r])=>distance(o,work.x+f*c,work.z-f*s)<r+.035)))continue
  if(lots.some(b=>b.progress<1&&blocksWork(b,work)))continue
  return work
 }
}
export function blueprint(world,p,settlement,site,aim){
 const a={...aim},d=types[a.kind],lots=settlement.lots
 if(a.kind==='remove'){
  const id=lots.findIndex(b=>distance(geometryOf(b),a.x,a.z)<.43)
  return {a:id<0?a:lots[id],id,error:id<0?'Укажите постройку на земле':range(lots[id],p)>6.5?'Подойдите ближе к постройке':lots[id].food>0?'Сначала заберите еду из тайника':''}
 }
 if(a.kind==='wall'){
  let snap=.68,delta
  for(const other of lots)if(other.kind==='wall'){
   for(const i of [-1,1])for(const j of [-1,1]){
    const x=point(other,0,d.width*i),y=point(a,0,d.width*j)
    if(range(x,y)<snap){snap=range(x,y);delta={x:x.x-y.x,z:x.z-y.z}}
   }
  }
  if(delta){a.x+=delta.x;a.z+=delta.z;a.snap=true}
 }
 a.y=world.ground(a.x,a.z)
 const fail=error=>({a,error})
 if(range(a,p)>6.5)return fail('Подойдите ближе · максимум 6,5 м')
 if(a.kind==='den'&&site)return fail('У семьи уже есть берлога')
 if(world.flooded(a.x,a.z)||bankDistance(a.x,a.z)<.6)return fail('Здесь вода. Выберите сухое место')
 for(const b of lots){
  const joined=a.snap&&b.kind==='wall'&&range(a,b)>1.65&&[-1,1].some(i=>[-1,1].some(j=>range(point(a,0,d.width*i),point(b,0,d.width*j))<.001))
  if(b.progress<1&&b.work&&blocksWork(a,b.work))return fail('Оставьте проход к другой стройке')
  if(!joined&&intersects(a,b,.12))return fail('Место занято постройкой')
 }
 if(a.kind==='den'){
  const work=point(a,-2.52)
  const plan=spot(world,{...work,y:world.ground(work.x,work.z),yaw:a.yaw},true)
  if(!plan)return fail('Нужен свободный склон или корни дерева')
  if(lots.some(b=>distance(geometryOf(b),work.x,work.z)<1.5||distance(geometryOf(b),plan.grass.x,plan.grass.z)<1))return fail('Освободите место перед входом')
  if(range(p,a)<1.9)return fail('Вход слишком близко к медведю')
  return {a,plan}
 }
 if(site&&(distance(geometryOf(a),site.work.x,site.work.z)<1.5||range(a,site)<2.57||
  site.progress!==undefined&&distance(geometryOf(a),site.grass.x,site.grass.z)<1))return fail('Оставьте свободный проход к берлоге')
 const obstacles=world.near(a.x,a.z).filter(o=>o.type!=='structure')
 let lo=Infinity,hi=-Infinity
 for(const i of [-1,0,1])for(const j of [-1,-.5,0,.5,1]){
  const q=point(a,d.depth*i,d.width*j)
  if(world.flooded(q.x,q.z)||bankDistance(q.x,q.z)<.16)return fail('Край постройки попадает в воду')
  const y=world.ground(q.x,q.z)
  lo=min(lo,y);hi=max(hi,y)
  if(obstacles.some(o=>distance(o,q.x,q.z)<.21))return fail('Мешает дерево, камень или валежник')
  if(shape.some(([f,r])=>range(point(p,f),q)<r+.17))return fail('Отодвиньте постройку от медведя')
 }
 if(hi-lo>(a.kind==='bed'?.3:.59))return fail('Слишком крутой склон')
 const work=entrance(world,lots,a)
 if(!work)return fail('Нужен подход с одной из сторон')
 a.work=work;a.progress=0
 a.paid=false
 return {a}
}
export function supplies(world,p,used,radius=2){
 const nodes=[],i=floor(p.x/7),j=floor(p.z/7)
 for(let x=i-radius;x<=i+radius;x++)for(let z=j-radius;z<=j+radius;z++){
  const rand=randomSeed(hash(x,z,359)),id=x+','+z
  const kind=((x+2*z)%3+3)%3
  if(used[id])continue
  for(let k=0;k<14;k++){
   const a={id,kind,x:7*(x+.08+.84*rand()),z:7*(z+.08+.84*rand())}
   if(bankDistance(a.x,a.z)<.4||world.near(a.x,a.z).some(b=>distance(b,a.x,a.z)<.7))continue
   a.y=world.ground(a.x,a.z);a.yaw=rand()*PI;nodes.push(a);break
  }
 }
 return nodes.sort((a,b)=>range(a,p)-range(b,p))
}
export function settlement(world,p,s,game,camp){
 const data=game.life.settlement??={stock:[3,5,4],lots:[],used:{},year:game.life.winters}
 const {stock,lots}=data
 const out={data,nodes:[],seek:-1,message:'',action:'',target:null}
 let job=null,lastCell='',lastCatch=null
 const site=()=>camp.site()
 // Prior saves deducted costs at placement. Only new orders start unpaid.
 for(const a of lots)if(!a.shared)a.paid??=true
 const orders=()=>lots.filter(a=>!a.shared&&a.progress<1)
 const remaining=a=>types[a.kind].cost.map((n,i)=>a.paid?0:n-(a.delivered?.[i]||0))
 const total=()=>orders().reduce((sum,a)=>remaining(a).map((n,i)=>sum[i]+n),[0,0,0])
 function pending(){
  if(job?.a)return job.a
  const queue=orders()
  if(queue.includes(out.focus))return out.focus
  out.focus=null
  return queue.sort((a,b)=>range(a.work,p)-range(b.work,p))[0]
 }
 const funded=()=>job?.a||lots.find(a=>!a.shared&&a.paid&&a.progress<1&&range(a.work,data.village||p)<17)
 const tell=message=>{s.story=message;s.storyUntil=p.clock+3.3;game.dirty=true}
 function refresh(){
  world.setStructures(lots.filter(a=>a.progress===1&&a.kind!=='bed').map(geometryOf))
  game.dirty=true;lastCell=''
 }
 function consider(aim){
  return blueprint(world,p,data,site(),aim)
 }
 function deliver(a){
  const need=remaining(a)
  if(need.every((n,i)=>stock[i]>=n)){
   if(!start(a)){tell('Подойдите со стороны входа');return}
   need.forEach((n,i)=>stock[i]-=n)
   a.paid=true;delete a.delivered;game.dirty=true
   return
  }
  a.delivered??=[0,0,0]
  let count=0
  need.forEach((n,i)=>{
   const amount=min(n,stock[i])
   stock[i]-=amount;a.delivered[i]+=amount;count+=amount
  })
  out.focus=a
  out.seek=remaining(a).findIndex(n=>n>0)
  tell((count?'Часть материалов на месте. ':'')+'По стрелке · '+resources[out.seek])
 }
 function start(a){
  const work=a.work
  const path=approach(world,p,work,work)
  if(!path||range(work,p)>6.6)return false
  job={a,path,elapsed:0}
  p.speed=p.turn=0
  return true
 }
 function commit(aim){
  const check=consider(aim)
  if(job||check.error)return false
  const {a,id,plan}=check
  out.seek=-1
  if(plan){
   if(!camp.claim(plan))return false
   p.denEntrance=plan.work
   out.dig=range(p,plan.work)<=denReach
   tell(out.dig?'Вход размечен':'Подойдите к метке берлоги')
  }else if(id!==undefined){
   lots.splice(id,1)
   if(out.focus===a)out.focus=null
   if(a.shared){
    if(a.paid)types[a.kind].cost.forEach((v,i)=>data.village.stock[i]+=v)
    tell('Площадка освобождена')
   }else{
    const refund=a.paid?types[a.kind].cost:a.delivered
    refund?.forEach((v,i)=>stock[i]+=v)
    tell(a.progress===1?'Материалы возвращены':'Заказ отменён · '+types[a.kind].name)
   }
  }else{
   lots.push(a)
   tell('В очереди · '+orders().length+' · '+types[a.kind].name)
  }
  s.started=true;refresh()
  if(id===undefined&&a.kind!=='hut')game.village?.found(plan?.work||a.work)
  return true
 }
 function benefits(){
  const home=site()?.work
  let wall=false,bed=false
  s.resting=s.protected=false
  for(const a of lots){
   if(a.progress<1)continue
   const near=range(a,p)
   if((a.kind==='bed'&&near<1.2||a.kind==='hut'&&range(a.work,p)<2.4)&&abs(p.speed)<.08)s.resting=true
   if(a.kind==='roof'&&near<5)s.protected=true
   if(home&&range(a,home)<9){
    if(a.kind==='wall')wall=true
    if(a.kind==='bed')bed=true
   }
  }
  s.insulation=(wall?4:0)+(bed?3:0)
  if(s.overflow>0){
   const store=lots.filter(a=>(a.kind==='store'||a.kind==='hut')&&a.progress===1&&range(a,p)<35&&(a.food||0)<40).sort((a,b)=>range(a,p)-range(b,p))[0]
   if(store){
    const amount=min(s.overflow,40-(store.food||0))
    store.food=(store.food||0)+amount
    tell(types[store.kind].name+' · запас еды '+Math.round(store.food)+'%')
   }
   s.overflow=0
  }
 }
 function update(input,dt){
  if(data.year!==game.life.winters){data.year=game.life.winters;data.used={};lastCell=''}
  const cell=floor(p.x/7)+','+floor(p.z/7)
  if(lastCell!==cell){out.nodes=supplies(world,p,data.used);lastCell=cell;out.nodesChanged=true}
  if(lastCatch!==p.crashes){
   if(lastCatch!==null&&p.crashes>lastCatch){stock[0]+=2;stock[1]+=3;tell('Упавший ствол · +2 бревна и 3 ветки')}
   lastCatch=p.crashes
  }
  benefits()
  const a=pending()
  const nearest=out.nodes.filter(v=>out.seek<0||out.seek===v.kind).sort((a,b)=>range(p,a)-range(p,b))[0]
  const store=lots.filter(o=>(o.kind==='store'||o.kind==='hut')&&o.progress===1&&range(o.kind==='hut'?o.work:o,p)<2.34).sort((a,b)=>(b.food||0)-(a.food||0))[0]
  const gather=nearest&&!data.used[nearest.id]&&range(nearest,p)<2.55
  const seeking=out.seek>=0
  const canWork=!seeking&&a&&range(a.work,p)<3,canEat=!seeking&&store?.food>0&&s.food<99.5
  const need=a&&remaining(a)
  const missing=need?.findIndex((n,i)=>stock[i]<n)
  const ready=missing===-1
  const laborLabel=a?.paid?'Достроить':ready?'Построить':need?.some((n,i)=>n&&stock[i])?'Доставить':'Искать · '+resources[missing]
  out.target=seeking?nearest:a?.work
  out.message=seeking?resources[out.seek]:a?types[a.kind].name+' · '+(a.paid?floor(a.progress*100)+'%':ready?'всё есть':resources[missing]+' +'+(need[missing]-stock[missing])):''
  if(job?.node)out.message=resources[job.node.kind]+' · '+floor(100*job.elapsed/1.3)+'%'
  if(out.target&&!job)out.message+=' · '+Math.round(range(out.target,p))+' м'
  if(seeking&&!nearest)out.message+=' · ищите на суше'
  out.action=job?'Прервать':canWork?laborLabel:canEat?'Поесть · '+Math.ceil(store.food)+'%':gather?'Собрать · '+resources[nearest.kind]:seeking?'Снять метку':''
  if(!out.message&&store)out.message=types[store.kind].name+' · '+Math.ceil(store.food||0)+'/40%'
  if(!out.message&&s.resting)out.message='Отдых · расход сил −50%'
  if(!out.message&&s.protected)out.message='Под навесом'
  const moving=abs(input.forward)+abs(input.turn)>.12
  if(job&&(moving||input.labor)){job=null;tell('Работа приостановлена')}
  else if(input.labor&&!job&&!p.hunt&&!p.working&&!p.signal&&!p.climb&&!p.carry&&!s.sleeping&&!(s.meal>0)){
   if(canWork)deliver(a)
   else if(canEat){
    const n=min(100-s.food,store.food)
    s.food+=n;store.food-=n
    tell(types[store.kind].name+' · +'+Math.round(n)+'% сытости')
   }else if(gather){
    job={node:nearest,elapsed:0,angle:Math.atan2(p.z-nearest.z,nearest.x-p.x)}
    s.started=true;p.turn=p.speed=0
   }else if(out.seek>=0)out.seek=-1
  }
  if(!job)return false
  const path=job.path
  if(path&&path.elapsed<path.duration){
   const t=smooth(0,path.duration,path.elapsed+=dt)
   const x=path.x+t*(path.end.x-path.x),z=path.z+t*(path.end.z-path.z)
   p.phase+=hypot(x-p.x,z-p.z)/1.247;p.x=x;p.z=z;p.yaw=path.yaw+path.angle*t;p.aligning=true
  }else if(job.node){
   const t=min(1,(job.elapsed+=dt)/1.3),b=job.angle-p.yaw
   p.yaw+=Math.atan2(sin(b),cos(b))*smooth(0,.35,t)
   p.noseDown=sin(PI*t);p.dig=.27*p.noseDown;p.rake=4*PI*t
   if(t===1){
    const {id,kind}=job.node,n=[2,4,4][kind]
    stock[kind]+=n;data.used[id]=true;lastCell='';out.seek=-1
    job=null;tell(resources[kind]+' · +'+n)
   }
  }else{
   const q=a.progress=min(1,a.progress+dt*(1+.1*(s.skills?.strength||0))/({wall:3.3,bed:2.4,store:3,roof:4.7,hut:7})[a.kind])
   p.rake=q*PI*10;p.dig=.85*sin(PI*q)**.46;p.noseDown=.6*p.dig
   if(floor(q*8)>floor((job.last||0)*8))p.scoops=(p.scoops||0)+1
   job.last=q
   if(q===1){job=null;tell(types[a.kind].name+' · готово');refresh()}
  }
  p.working=!!job
  return !!job
 }
 refresh()
 function collect(node){
  if(data.used[node.id]||job?.node?.id===node.id||out.target?.id===node.id)return false
  data.used[node.id]=true;lastCell='';game.dirty=true
  return true
 }
 function help(a,amount){
  if(!a.paid||a.progress>=1||!lots.includes(a))return
  // Leave room for the player to walk off a foundation before it becomes solid.
  a.blocked=a.kind!=='bed'&&shape.some(([f,r])=>{
   const q=point(p,f)
   return distance(geometryOf(a),q.x,q.z)<r+.08
  })
  if(a.blocked)return
  a.progress=min(1,a.progress+amount)
  if(a.progress<1)return
  if(job?.a===a){job=null;p.working=false}
  refresh();tell(types[a.kind].name+' · построено вместе')
 }
 return Object.assign(out,{consider,commit,update,pending,orders,remaining,total,funded,benefits,help,collect,active:()=>!!job})
}
