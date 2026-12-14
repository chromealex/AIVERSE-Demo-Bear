import {journeys} from './journeys.js'
import {nature} from './events.js'
import {approach} from './den.js'
import {bankDistance,riverIndex,riverX,smooth,distance,damp} from './world.js'
const {cos,sin,atan2,hypot,min,max,abs,PI}=Math
export function wintersText(n){
 const unit=n%100>=11&&n%100<=14?'зим':n%10===1?'зима':n%10>=2&&n%10<=4?'зимы':'зим'
 return n+' '+unit
}
export const dist=(a,b)=>hypot(a.x-b.x,a.z-b.z)
const towards=(a,b)=>atan2(a.z-b.z,b.x-a.x)
const turn=(a,b)=>atan2(sin(b-a),cos(b-a))
const labels=['Уроки матери','Свои угодья','Встреча в лесу','Первая весна','Медвежата','Хозяин тайги']
const key='taiga.dynasty.1'
export function restore(){
 try{
  const v=JSON.parse(localStorage.getItem(key))
  if(v?.life?.generation>0&&v.camp&&v.player&&v.stats){
   // Older versions saved the tenth spring as a forced ending.
   if(v.stats.lost&&v.stats.reason==='Десять зим позади'&&v.life.winters>=10){
    v.stats.lost=false
    delete v.stats.reason
   }
   return v
  }
 }catch{}
}
export function save(snapshot){
 try{localStorage.setItem(key,JSON.stringify(snapshot));return true}catch{return false}
}
export function reset(){try{localStorage.removeItem(key)}catch{}}
export function founder(){
 return {name:'Бурый',generation:1,history:[],winters:0,marks:[],paired:false,born:0,feeds:0,
  fished:false,swam:false,climbed:false,guarded:false,grown:false,repelled:0,contested:false,
  cubs:['Искра','Кедр'],age:0,pressure:0,alert:'',logs:[],kills:0}
}
export function succeed(snapshot,index){
 const {life:l,camp:c}=snapshot
 if(!l.grown||!l.cubs[index]||!c.site)return null
 const child=founder()
 child.name=l.cubs[index];child.generation=l.generation+1
 if(l.atlas){
  const {counts,sites,areas}=l.atlas
  child.atlas={counts,sites,areas,year:0}
 }
 child.age=2;child.marks=l.marks;child.settlement=l.settlement;child.contested=false
 child.history=[...l.history,{name:l.name,winters:l.winters,marks:l.marks.length,kills:l.kills,deeds:l.deeds||0}]
 if(child.generation%2===0)child.cubs=['Роса','Гром']
 child.logs=['Наследство рода — лагерь и метки. Предок — '+l.name]
 return {life:child,camp:{...c,index:2,elapsed:0},stats:{food:66,fish:0,game:0,started:false},
  player:{...c.site.work,yaw:c.site.yaw+PI,travel:0}}
}
export function actor(){
 return {x:0,z:0,y:0,yaw:0,phase:0,clock:0,gait:0,drive:1,steer:0,run:0,recoil:0,impact:0,tilt:0,active:false}
}
export function start(a,role,pt,size,tone){
 Object.assign(a,actor(),{role,attack:null,stagger:null,rest:0,haul:null,node:null,goal:null,active:true,x:pt.x,z:pt.z,size,tone,flee:0,tree:null,noseDown:0,roar:0})
}
export function move(world,a,aim,pace,dt,stop=.24,braking=2.5){
 const gap=dist(a,aim),heading=towards(a,aim)
 let speed=min(pace,max(0,gap-stop)*braking),theta=heading
 if(speed>.05){
  // Sample a fan of short steps. Keep a side preference until clear of a trunk.
  const near=world.near(a.x,a.z)
  let best=-Infinity
  for(const arc of [0,.5,-.5,1,-1,1.55,-1.55,2.1,-2.1]){
   const ang=heading+arc,reach=min(.87,gap)
   const x=a.x+cos(ang)*reach,z=a.z-sin(ang)*reach
   let score=cos(arc)-.12*abs(turn(a.yaw,ang))
   for(const o of near){
    if(o.type==='log'||o.type==='stump')continue
    const clearance=distance(o,x,z)
    if(clearance<a.size*.35)score-=4*(a.size*.35-clearance)
   }
   if(score>best){best=score;theta=ang}
  }
 }
 if(gap>stop+.07)a.yaw+=turn(a.yaw,theta)*(1-Math.exp(-dt*8))
 const step=speed*dt
 a.x+=cos(theta)*step;a.z-=sin(theta)*step
 a.phase+=step/(a.size*(speed>2.6?2.16:1.28))
 a.gait=damp(a.gait,smooth(.06,.68,speed),10,dt)
 a.run=damp(a.run,smooth(1.7,3.8,speed),8,dt)
 a.clock+=dt
 const floor=world.footing(a.x,a.z)
 a.y=bankDistance(a.x,a.z)<3.4?max(floor,world.level(a.x,a.z)-.64*a.size):floor
 a.swim=a.y>floor+.01
 a.tilt=0
}
export function clearing(world,pt,angle,r){
 for(let i=0;i<32;i++){
  const t=angle+i*2.4,x=pt.x+r*cos(t),z=pt.z-r*sin(t)
  if(bankDistance(x,z)>.65&&world.near(x,z).every(o=>distance(o,x,z)>.89))return {x,z}
 }
 return {x:pt.x,z:pt.z}
}
export function campaign(world,p,s,calendar,prior){
 const l=prior||founder(),cal=calendar.calendar
 const family=[actor(),actor()],visitor=actor(),partner=actor()
 const game={life:l,family,visitor,partner,command:null,target:null,title:'',detail:'',task:'',action:'',storage:true}
 let oldYear=cal.years,hits=s.fish+s.game,fish=s.fish,lastSeason=-1,scan=0,tree=null
 let signal=null,swim=0,retire=0
 const home=()=>cal.home?.work
 const say=(text,log=false)=>{
  s.story=text;s.storyUntil=p.clock+4.4
  if(log){l.logs.unshift(text);l.logs.length=min(l.logs.length,16);game.dirty=true}
 }
 const adult=()=>l.age>=2
 const forestEvents=nature(world,p,s,cal,game,{say,clearing,move,actor,start})
 const wild=()=>l.born&&!l.grown
 const together=()=>family.every(a=>a.active&&a.role==='cub'&&dist(a,p)<8)
 const base=()=>l.settlement?.village||home()||calendar.site()?.work||l.familyBase
 l.familyBase??={x:l.partner?.x??p.x,z:l.partner?.z??p.z}
 l.following=!!l.following
 const trips=game.journeys=journeys(world,p,s,calendar,game,say)
 function roam(a,slot,dt){
  const cycle=Math.floor(a.clock/9)+slot
  if(a.cycle!==cycle){
   a.cycle=cycle
   a.patch=clearing(world,base(),cycle*2.4+slot,2+slot*.85)
  }
  move(world,a,s.started&&!s.sleeping?a.patch:a,dist(a,base())>10?3.8:1.15,dt,.4)
  a.noseDown=(1-a.gait)*(.4+.24*sin(a.clock*2.7))
 }
 function callFamily(){
  if(adult()&&!l.paired||l.alert||s.sleeping||p.signal||p.working||p.hunt||p.climb||p.carry)return
  l.following=!l.following
  delete l.greeting
  s.started=game.dirty=true
  if(l.following)game.sound='call'
  say(l.following?'Семья идёт на зов':l.settlement?.village?'Семья возвращается в лагерь':'Семья возвращается на поляну')
 }
 function conditions(dt=0){
  forestEvents.update(dt)
  const frost=game.event==='Ранний мороз',dry=game.event==='Засуха'
  s.dynasty=true
  const ageCost=min(l.winters,10)
  s.sleepCost=18+ageCost+(frost?10:0)-(s.insulation||0)
  s.drain=(1+ageCost*.035+(dry?.35:0)+(s.winter&&frost?.65:0))*(s.resting?.5:1)/cal.secondsPerTick(s)
  s.migration=game.event==='Миграция стад'
  s.sharing=!!wild()&&together()&&(!l.fished||l.feeds<2||l.care<75)
  const protectedLand=l.marks.some(m=>dist(m,p)<25)
  s.yield=(protectedLand?1.14:1)*(dry?.75:1)*(s.sharing?.81:1)
  game.bonus=protectedLand
 }
 // A single bear keeps its own foraging ground across saves and changes of season.
 // Only a confirmed partner follows the family or works at camp.
 function findGlade(){
  const campSite=calendar.site()?.work||l.settlement?.village
  for(let i=0;i<48;i++){
   const yaw=p.yaw+(i%2?1:-1)*(.18+.21*i)+sin(l.generation*4)*.26
   const radius=52+9*abs(sin(p.x*.39+p.z*.17+i))
   const q={x:p.x+cos(yaw)*radius,z:p.z-sin(yaw)*radius}
   if(bankDistance(q.x,q.z)<5||campSite&&dist(campSite,q)<44)continue
   const glade=clearing(world,q,yaw,2.4)
   if(dist(glade,q)>0)return glade
  }
 }
 function preparePartner(){
  if(!adult()||partner.active)return
  if(l.paired){
   const saved=l.partner
   start(partner,'partner',saved||clearing(world,base(),p.yaw+PI,3),1,.86)
   partner.yaw=saved?.yaw??p.yaw;partner.haul=saved?.haul??null
   return
  }
  const trail=l.search??={origin:{x:p.x,z:p.z}}
  if(!trail.glade){
   if(dist(p,trail.origin)<14||l.alert||s.sleeping||p.working||p.hunt||p.climb)return
   if((trail.retry||0)>p.travel)return
   const q=findGlade()
   if(!q){trail.retry=p.travel+5;return}
   Object.assign(trail,{glade:q,...q,yaw:p.yaw+1.6})
   say('Ветер принёс запах другого медведя. Идите по следу',true)
  }
  start(partner,'mate',trail,1,.86)
  partner.yaw=trail.yaw
 }
 function companion(dt){
  const a=partner
  if(!a.active)return
  const gap=dist(a,p)
  if(l.greeting){
   l.greeting.remaining=(l.greeting.remaining??4)-dt
   if(l.greeting.remaining<=0||dist(p,l.greeting)>1.1||p.working||p.hunt||p.climb||s.sleeping||l.alert)delete l.greeting
  }
  if(l.paired&&l.greeting){
   move(world,a,a,0,dt)
   a.yaw+=turn(a.yaw,towards(a,p))*(1-Math.exp(-dt*3))
   a.noseDown=signal?.type==='pair'?.38*sin(PI*signal.elapsed/signal.duration):.05
   return
  }
  if(l.paired){
   if(!a.onDuty&&!l.following)roam(a,2,dt)
   else if(!a.onDuty){
    const offset=wild()?2.45:1.75
    const goal={x:p.x-1.6*cos(p.yaw)+offset*sin(p.yaw),z:p.z+1.6*sin(p.yaw)+offset*cos(p.yaw)}
    a.noseDown=0
    move(world,a,s.started&&!s.sleeping?goal:a,gap>5?7:4,dt,.55)
   }
   l.partner={x:a.x,z:a.z,yaw:a.yaw,haul:a.haul}
   return
  }
  if(gap>66)return
  const t=l.search
  if(gap<8){
   if(!t.seen){t.seen=true;say('Медведь заметил вас. Подойдите на три метра',true)}
   move(world,a,a,0,dt)
   a.yaw+=turn(a.yaw,towards(a,p))*(1-Math.exp(-dt*2))
   a.noseDown=.08+.07*sin(a.clock*2)
  }else{
   if(!t.goal||(t.time-=dt)<=0){
    t.goal=dist(a,t.glade)>4?t.glade:clearing(world,t.glade,a.yaw+2.4,3.3)
    t.time=8
   }
   move(world,a,t.goal,.63,dt,.35)
   a.noseDown=(1-a.gait)*(.45+.28*sin(a.clock*2))
  }
  t.x=a.x;t.z=a.z;t.yaw=a.yaw
 }
 function prepare(){
  const role=!adult()?'mother':wild()?'cub':null
  if(role&&(!family[0].active||family[0].role!==role)){
   family.forEach((a,i)=>{
    const mom=role==='mother'
    if(mom&&i)return
    const saved=l.relatives?.[i]?.role===role?l.relatives[i]:null
    start(a,role,saved||clearing(world,base(),p.yaw+(mom?-.46:2.1+i*2),mom?3.1:1.7),mom?1.04:.43,mom?.93:i?.79:1.24)
    a.yaw=saved?.yaw??p.yaw+1.79;a.haul=saved?.haul??null
    a.cycle=null
   })
  }
  if(l.alert&&l.alert!=='pack'&&!visitor.active){
   const wolf=l.alert==='wolf',base=wolf?p:l.marks[l.marks.length-1]||p
   start(visitor,l.alert,clearing(world,base,p.yaw+1,wolf?9:4),wolf?.73:1.13,.61)
  }
  preparePartner()
 }
 function danger(kind){
  l.alert=kind;l.pressure=0;visitor.active=false
  say(kind==='wolf'?'Волк идёт по следу. Подойдите и зарычите':'Медведь у метки. Отгоните соперника')
 }
 function milestone(){
  l.following=false;l.winters++;l.age=adult()?l.age+1:1;l.contested=false
  forestEvents.update(0)
  say((l.winters%10===0?'Юбилейная весна':'Новая весна')+' · позади '+wintersText(l.winters),true)
  if(l.paired&&!l.born){
   l.born=l.winters;l.care=90
   say('В берлоге родились '+l.cubs.join(' и '),true)
  }
 }
 // Optional goals begin only once the cubs are independent. The snapshot
 // includes the starting counts, so reloads never count last year's catch.
 function annualGoal(){
  if(!l.grown||!home()||s.lost)return
  if(l.deed?.year!==l.winters){
   l.deed={year:l.winters,fish:s.fish,game:s.game,far:false,done:false}
   game.dirty=true
  }
  const a=l.deed
  if(a.done)return
  let complete=false
  switch(game.event){
   case 'Неурожайный год':complete=s.fish-a.fish>=3;break
   case 'Миграция стад':complete=s.game-a.game>=2;break
   case 'Ранний мороз':complete=s.food>=85&&dist(p,home())<=4;break
   default:
    if(!a.far&&dist(p,home())>=150){a.far=true;game.dirty=true}
    complete=a.far&&dist(p,home())<=4
  }
  if(complete){
   a.done=true;l.deeds=(l.deeds||0)+1
   say('Дело года выполнено · '+game.event,true)
  }
 }
 function guideElder(){
  const a=l.deed
  const hint=' Когда захотите сменить героя, выберите наследника ниже.'
  function offer(title,task,point=null){
   game.title='Дело года';game.task=title;game.target=point
   game.detail=task+' Это дело можно пропустить.'+hint
  }
  if(!a||a.done){
   game.title=labels[5];game.task=a?'Дело года выполнено':'Исследуйте тайгу';game.target=null
   game.detail='Продолжайте жить в тайге. Весной появится новое дело.'+hint
  }else if(game.event==='Неурожайный год'){
   offer('Поймайте лосося · '+(s.fish-a.fish)+'/3','Когда дичи мало, выручает рыбалка. Поймайте трёх лососей.',{x:riverX(riverIndex(p.x,p.z),p.z),z:p.z})
  }else if(game.event==='Миграция стад'){
   offer('Добудьте дичь · '+(s.game-a.game)+'/2','Поймайте двух зверей. Ищите оленей на опушках и зайцев в подлеске.')
  }else if(game.event==='Ранний мороз'){
   offer(s.food>=85?'Вернитесь к берлоге':'Наберите 85% сытости','Подойдите к берлоге с сытостью не ниже 85%. Можно воспользоваться тайником.',s.food>=85?home():null)
  }else{
   offer(a.far?'Вернитесь к берлоге':'Отойдите от дома на 150 м','Разведайте дальние угодья. Отойдите от берлоги на 150 метров и вернитесь к входу.',a.far?home():null)
  }
 }
 function progress(dt){
  if(cal.years!==oldYear){oldYear=cal.years;milestone()}
  if(lastSeason!==cal.index){
   lastSeason=cal.index
   if(cal.index===2&&l.winters>0&&!l.born)say(game.event+' · новый год в тайге')
  }
  if(s.fish+s.game>hits){
   l.kills++;game.dirty=true
   if(wild()&&together()){
    l.feeds++;l.care=min(100,l.care+38)
    if(s.fish>fish)l.fished=true
    say(s.fish>fish?'Медвежата научились ловить рыбу':'Вы поделились добычей с медвежатами',true)
   }
   hits=s.fish+s.game;fish=s.fish
  }
  if(!adult()&&s.fish&&s.game){
   l.following=false;l.age=2;retire=p.clock+7;say('Вы выросли. Исследуйте лес в поисках пары',true)
  }
  if(wild()){
   if(!s.sleeping&&s.started)l.care=max(0,l.care-dt*(s.resting?.5:1)*(l.following&&family.some(a=>dist(a,p)>12)?.42:.13)/cal.secondsPerTick(s))
   if(together()&&family.every(a=>a.swim)&&bankDistance(p.x,p.z)<-.5&&world.ice(p.x,p.z)<.1)swim+=dt
   if(swim>1.3&&!l.swam){l.swam=true;say('Медвежата держатся на воде',true)}
   if(l.following&&p.climb?.tree&&!p.climb.flex&&p.climb.rise>.85&&!l.climbed&&family.some(a=>dist(a,p)<7)){
    for(const a of family)a.tree??={x:p.climb.ob.x,z:p.climb.ob.z,r:p.climb.ob.r,t:0}
   }
   if(together()&&!l.guarded&&!l.alert&&l.feeds>=1&&bankDistance(p.x,p.z)>.4)danger('wolf')
   if(l.care<=0){
    delete l.relatives;l.born=0;l.feeds=0;l.swam=l.fished=l.climbed=l.guarded=false
    family.forEach(a=>a.active=false);l.alert='';visitor.active=false
    say('Вы потеряли выводок. Следующей весной можно попробовать снова',true)
   }else if(l.winters>l.born&&l.feeds>=2&&l.fished&&l.swam&&l.climbed&&l.guarded){
    l.grown=true;retire=p.clock+7
    say('Наследники выросли. Передать владения можно в журнале рода',true)
   }
  }
  if(!l.alert&&!l.contested&&l.marks.length>=3&&!wild()&&!s.sleeping&&!s.lost)danger('rival')
 }
 function companions(dt){
  family.forEach((a,i)=>{
   if(!a.active)return
   const mother=a.role==='mother',side=i?1:-1
   if(!mother)a.size=damp(a.size,l.grown?.88:.42+min(.33,.061*l.feeds+.14*(l.winters-l.born)),1.6,dt)
   if(a.onDuty)return
   const leaving=mother?adult():l.grown
   if(leaving&&p.clock>retire){a.active=false;return}
   if(!leaving&&!l.following){
    a.tree=null;a.onBark=false
    roam(a,i,dt);return
   }
   const forward=leaving?14:mother?1.88:-1.43
   const offset=leaving?side*8:mother?1.6:side*1.04
   let goal={x:p.x+cos(p.yaw)*forward+sin(p.yaw)*offset,z:p.z-sin(p.yaw)*forward+cos(p.yaw)*offset}
   if(!mother){
    if(a.tree&&dist(a.tree,p)>9)a.tree=null
    if(a.tree){
     const t=a.tree,k=t.t
     const r=t.r+.24
     goal={x:t.x+r*cos(p.yaw+side*1.5),z:t.z-r*sin(p.yaw+side*1.5)}
     if(k>0||dist(a,goal)<.55)t.t+=dt
    }
   }
   if(!s.started)goal=a
   move(world,a,goal,leaving?3:dist(a,p)>5?6.6:4,dt)
   if(a.tree&&a.tree.t>0){
    const t=a.tree,q=smooth(0,1.3,t.t)*(1-smooth(1.7,3,t.t))
    a.tilt=q*1.21;a.y+=q*1.08;a.onBark=q>0;a.yaw=towards(a,t)
    a.phase+=dt;a.gait=q
    if(t.t>3){
     a.tree=null
     if(!l.climbed){l.climbed=true;say('Медвежата освоили лазание',true)}
    }
   }
   if(!a.tree)a.onBark=false
   if(a.swim&&a.gait>.2&&Math.floor(p.clock*3)!==Math.floor((p.clock-dt)*3))game.ripple?.(a.x,a.z,p.clock,.48)
   a.noseDown=p.hunt?.fed&&dist(a,p)<3?.75:0
  })
  companion(dt)
  const a=visitor
  if(!a.active)return
  const gap=dist(a,p)
  if(a.flee){
   if(forestEvents.stagger(a,dt))return
   const f=towards(p,a)
   move(world,a,{x:a.x+10*cos(f),z:a.z-10*sin(f)},4,dt)
   if(gap>21||p.clock>a.flee)a.active=false
  }else{
   const wolf=a.role==='wolf',goal=wolf?family[0]:l.marks[l.marks.length-1]
   if(!goal){a.active=false;l.alert='';return}
   if(wolf){
    forestEvents.wolf(a,goal,dt)
    if(gap>28&&dist(a,goal)>24){
     a.active=false;l.alert='';l.guarded=true
     say('Вы увели медвежат от волка',true)
    }
    return
   }
   move(world,a,s.started?goal:a,1.55,dt,1.35)
   a.roar=.5*max(0,sin(p.clock*3))
   if(dist(a,goal)<2.5&&!s.sleeping&&s.started){
    l.pressure+=dt
    if(l.pressure>68){
     l.marks.pop();l.alert='';a.flee=p.clock+5;l.pressure=0
     say('Соперник стёр одну из меток',true)
    }
   }
  }
 }
 function scanTrees(){
  let best=Infinity
  tree=null
  const i=Math.floor(p.x/16),j=Math.floor(p.z/16)
  for(let u=i-1;u<=i+1;u++)for(let v=j-1;v<=j+1;v++)
   for(const a of world.patch(u,v).trees){
    const d=dist(a,p)
    if(a.width<.28||d>best||l.marks.some(m=>dist(m,a)<4.5))continue
    best=d;tree=a
   }
 }
 function guide(){
  const target=(title,name,pt,detail)=>{
   game.title=title;game.task=name;game.target=pt;game.detail=detail
  }
  const who=l.alert==='pack'?game.threat:l.alert?(visitor.active&&!visitor.flee?visitor:null):(!l.paired&&partner.active?partner:null)
  const reachable=who&&dist(p,who)<=(l.alert?6:3.35)
  const mark=adult()&&tree&&dist(tree,p)<tree.r+2.08&&l.marks.length<12
  game.command=reachable?(l.alert?'roar':'pair'):l.alert?'':mark?'mark':''
  game.action=({roar:'Зарычать',pair:'Создать пару',mark:'Пометить дерево'})[game.command]||''
  if(signal)game.action=''
  if(l.alert==='pack'){
   target('Защита семьи',!who?'Стая отступает':reachable?'Отбейте нападение':'Рёв действует с 6 м',who,
    'Удар лапой встречает ближайшего волка в прыжке. Рёв прогоняет всю стаю в радиусе 6 м.')
  }else if(l.alert){
   target(l.alert==='wolf'?'Защита семьи':'Чужой след',reachable?l.alert==='wolf'?'Защитите малыша':'Зарычите, чтобы прогнать':l.alert==='wolf'?'Волк у медвежат':'Защитите метку',who,l.alert==='wolf'?'Волк бросается на медвежонка. Подойдите к волку и ударьте лапой вблизи или зарычите с расстояния до 6 м.':'Подойдите на 6 метров и зарычите, пока соперник не стёр метку.')
  }else if(!adult()){
   const river={x:riverX(riverIndex(p.x,p.z),p.z),z:p.z}
   target(labels[0],!s.game&&!s.fish?'Поймайте дичь и рыбу':s.game?'Поймайте лосося':'Догоните зайца',s.game?river:null,
    'Позовите мать, если хотите идти вместе. Догоните зайца и поймайте лосося в реке. Медвежонок сам сделает бросок.')
  }else if(!l.paired){
   const close=who&&dist(p,who)<14
   target(labels[2],reachable?'Создайте пару':close?'Подойдите к медведю':who?'Идите по запаху':'Исследуйте лес',
    close?who:l.search?.glade,who?'След ведёт на лесную поляну. Подойдите к медведю на три метра и нажмите «Создать пару».':'Пройдите дальше в лес. Когда почуете другого медведя, стрелка укажет на поляну. Метки и берлога для знакомства не нужны.')
  }else if(!cal.home){
   target(labels[1],'Подготовьте берлогу',p.denEntrance,'Остановитесь на сухом склоне. Выкопайте нору и принесите траву для подстилки до зимы.')
  }else if(!l.born){
   target(labels[3],'Перезимуйте в берлоге',home(),'Накопите '+(s.sleepCost+6)+'% сытости и вернитесь к берлоге осенью или зимой. Весной появятся медвежата.')
  }else if(!l.grown){
   const starving=l.care<32
   const task=starving?'Срочно накормите малышей':!l.fished?'Покажите, как ловить рыбу':!l.swam?'Переплывите реку вместе':l.feeds<2?'Поделитесь добычей · '+l.feeds+'/2':!l.climbed?'Залезьте на дерево шагом':!l.guarded?'Защитите медвежат':'Проведите зиму вместе'
   const river={x:riverX(riverIndex(p.x,p.z),p.z),z:p.z}
   target(labels[4],task,starving?null:!l.fished||!l.swam?river:!l.climbed?tree:l.guarded?home():null,
    'Позовите семью перед выходом из лагеря. Держите обоих малышей в пределах 8 м. Поделитесь двумя уловами, покажите рыбалку, плавание и лазание, прогоните волка и переживите вместе зиму.')
  }else{
   guideElder()
  }
 }
 // A tap during the telegraph can meet a leaping wolf. Only one
 // animal is targeted. Recheck range and cover at contact.
 let guard=0,lastSide=-1
 function inReach(w){
  if(!w?.active||w.flee||w.swim||dist(p,w)>2.38*(p.size||1)||abs(w.y-p.y)>.92)return false
  for(const ob of world.near(p.x,p.z)){
   for(let i=1;i<=8;i++){
    if(distance(ob,p.x+(w.x-p.x)*i/9,p.z+(w.z-p.z)*i/9)<.1)return false
   }
  }
  return true
 }
 function defend(dt,command){
  const pack=l.alert==='pack'
  const who=pack?game.threat:l.alert==='wolf'?visitor:null
  game.canSwat=!!who&&who.active&&!who.flee&&dist(p,who)<=6&&!p.swim&&
   !signal&&!p.climb&&!p.working&&!p.hunt&&!p.carry&&!s.sleeping
  if(!game.canSwat||command===true)guard=0
  else if(command==='swat')guard=2.2+.2*trips.levels.strength
  else guard=max(0,guard-dt)
  game.guarding=guard>0
  if(!guard)return
  let target=null
  for(const w of pack?game.incident.wolves:[visitor]){
   // Don't spend a queued strike on a wolf already backing out of reach.
   if(w.rest>1.75&&dist(p,w)>1.52)continue
   if(inReach(w)&&(!target||dist(p,w)<dist(p,target)))target=w
  }
  if(!target)return
  const angle=towards(p,target),gap=turn(p.yaw,angle)
  lastSide=abs(gap)<.2?-lastSide:gap<0?1:-1
  signal={type:'swat',elapsed:0,duration:.72,angle,target,side:lastSide,pack}
  p.signal=.001;guard=0;game.guarding=game.canSwat=false
 }
 function act(){
  const type=game.command
  if(!type||signal||p.hunt||p.working||p.carry||p.climb||s.sleeping||s.lost)return
  signal={type,tree,elapsed:0,duration:type==='mark'?1.32:1.04,angle:p.yaw}
  if(type==='mark'){
   const yaw=towards(p,tree),gap=tree.r+1.29
   const aim={x:tree.x-cos(yaw)*gap,z:tree.z+sin(yaw)*gap}
   signal.approach=approach(world,p,aim,{yaw})
   if(!signal.approach){signal=null;say('Отступите на шаг и повернитесь к дереву');return}
   signal.angle=yaw
  }
  if(type==='pair'||type==='roar'){
   signal.pack=l.alert==='pack'
   signal.angle=towards(p,type==='pair'?partner:signal.pack?game.threat:visitor)
  }
  s.started=true;p.signal=.001
 }
 function gesture(dt){
  if(!signal)return
  const a=signal,walk=a.approach
  if(walk&&walk.elapsed<walk.duration){
   const t=smooth(0,walk.duration,walk.elapsed+=dt)
   const x=walk.x+(walk.end.x-walk.x)*t,z=walk.z+(walk.end.z-walk.z)*t
   p.phase+=hypot(x-p.x,z-p.z)/1.247
   p.x=x;p.z=z;p.y=world.ground(x,z);p.yaw=walk.yaw+walk.angle*t
   p.gait=.55*sin(PI*t)
   return
  }
  const t=min(1,(a.elapsed+=dt)/a.duration)
  p.signal=a.elapsed
  if(a.type==='swat'){
   if(t<.28)a.angle=towards(p,a.target)
   p.yaw+=turn(p.yaw,a.angle)*smooth(0,.27,t)
   p.swat={side:a.side,t}
   if(!a.done&&t>=.36){
    a.done=true
    const valid=a.pack?l.alert==='pack'&&game.incident?.wolves?.includes(a.target):l.alert==='wolf'
    if(valid&&inReach(a.target)&&abs(turn(p.yaw,towards(p,a.target)))<.86){
     forestEvents.swat(a.target,a.side)
     trips.train('strength',12)
     game.sound='swat'
     game.fightResult={text:'Удар лапой · волк отбит',until:p.clock+.9}
    }else{
     game.sound='miss'
     game.fightResult={text:'Волк увернулся',until:p.clock+.9}
    }
   }
   if(t===1){signal=null;p.signal=0;p.swat=null}
   return
  }
  p.yaw+=turn(p.yaw,a.angle)*smooth(0,.27,t)
  const peak=sin(PI*t)**2
  p.scratch=a.type==='mark'?peak:0
  p.roar=a.type==='mark'?0:a.type==='pair'?.16*peak:peak
  if(a.type==='pair')p.noseDown=.32*peak
  if(t>.3&&!a.done){
   a.done=true
   if(a.type==='mark'){
    const {x,y,z,width}=a.tree
    l.marks.push({x,y,z,width,yaw:towards(a.tree,p)})
    say('Дерево помечено · '+l.marks.length+(l.marks.length<=3?' из 3':' из 12'),true)
   }else if(a.type==='roar'&&a.pack){
    forestEvents.roar()
   }else if(a.type==='roar'){
    if(l.alert==='wolf')l.guarded=true
    else l.contested=true
    l.alert='';l.repelled++;visitor.attack=null;visitor.flee=p.clock+5
    say('Опасность миновала',true)
   }else if(a.type==='pair'){
    l.paired=true;partner.role='partner';partner.noseDown=0
    l.greeting={x:p.x,z:p.z}
    l.partner={x:partner.x,z:partner.z,yaw:partner.yaw}
    delete l.search
    say(cal.home?'Теперь вы вместе. Весной появятся медвежата':'Теперь вы вместе. Подготовьте берлогу к зиме',true)
    l.familyBase={x:partner.x,z:partner.z}
   }
   game.sound=a.type
  }
  if(t===1){signal=null;p.signal=p.roar=p.scratch=0}
 }
 function step(dt,command=false){
  conditions(dt)
  if(!s.lost){
   progress(dt)
   annualGoal()
   prepare()
   if(command==='call')callFamily()
   game.village?.step(dt,l.following)
   companions(dt)
   p.meeting=partner.active&&(!l.paired||l.greeting)&&!l.alert&&dist(p,partner)<5.5?partner:null
   if(p.clock>=scan){scan=p.clock+.28;scanTrees()}
   guide()
   defend(dt,command)
   if(command===true)act()
   gesture(dt)
  }
  if(s.lost){game.command='';game.action=''}
  const mass=adult()?1+min(.1,l.winters*.016):.64+.115*Number(s.fish+s.game>0)+.07*l.age
  p.size=damp(p.size||mass,mass,1.18,dt)
  const footing=world.footing(p.x,p.z)
  p.onIce=!p.climb&&world.ice(p.x,p.z)>.72
  const level=world.level(p.x,p.z)
  p.swim=!p.climb&&!p.working&&!p.onIce&&footing<level-.63*p.size&&bankDistance(p.x,p.z)<3.4
  if(p.onIce)p.y=footing
  if(p.swim)p.y=level-.63*p.size+.015*sin(p.clock*4)
  trips.step(dt)
  if(!s.lost&&!s.sleeping){
   game.objective=game.task
   trips.guide()
  }
  p.tone=(l.name==='Искра'||l.name==='Роса'?1.2:l.name==='Гром'||l.name==='Кедр'?.84:1)+.14*smooth(6,10,l.winters)
  p.oldAge=smooth(6,10,l.winters)
  game.stage=adult()?l.winters>=7?'Старейшина':'Взрослый':'Медвежонок'
  game.dependents=!!wild()
 }
 game.step=step
 game.snapshot=()=>{
  if(!adult()||wild())l.relatives=family.map(({role,x,z,yaw,haul})=>({role,x,z,yaw,haul}))
  return {life:l,camp:calendar.save(),stats:{food:s.food,game:s.game,fish:s.fish,started:s.started,lost:s.lost,reason:s.reason},
   player:{x:p.x,z:p.z,yaw:p.yaw,travel:p.travel}}
 }
 conditions()
 return game
}
