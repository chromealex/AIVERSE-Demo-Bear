import {player,shape,distance,buildWorld} from '../docs/world.js'
import {geometryOf} from '../docs/building.js'
import assert from 'node:assert/strict'
const house=(x,z=0,yaw=0,kind='hut')=>geometryOf({x,z,yaw,kind,y:0})
const stump=(x,z=0)=>({type:'stump',x,z,r:.19,h:.7,y:0})
const branch=(x,z=0,a=0)=>({type:'log',x,z,dx:Math.cos(a),dz:Math.sin(a),half:2.3,r:.17,h:.34,y:0,y1:0,y2:0})
const wall=(x,z,a=0)=>house(x,z,a,'wall')
const cases={
 deadEnd:[wall(2,0),...[-1.2,1.2].flatMap(z=>[wall(.6,z,Math.PI/2),wall(-2,z,Math.PI/2)])],
 longFence:Array.from({length:7},(_,i)=>wall(2,(i-3)*2.6)),
 narrowEnd:[wall(2,0),...[-.79,.79].map(z=>wall(.6,z,Math.PI/2))],

 stump:[stump(4)],wall:[house(3,0,0,'wall')],hut:[house(3.8)],
 foot:[house(2.31)],touchStump:[stump(1.46)],touchWall:[house(1.5,0,0,'wall')],
 pair:[house(3,0),house(3,2.4)],corner:[house(3,0),house(1,2.15,Math.PI/2,'wall')],
 street:[house(3,1.9),house(3,-1.9)],hutrow:[house(3,0),house(3,2.6),house(3,-2.6)],
 fence:[house(4,0,0,'wall'),house(4,2.5,0,'wall'),house(4,-2.5,0,'wall')],
 u:[house(4,0,0,'wall'),house(2.3,1.36,Math.PI/2,'wall'),house(2.3,-1.36,Math.PI/2,'wall')],
 branch:[branch(5)],tip:[branch(5,.38,.1)],alley:[house(4,0),house(4,-2.25),stump(2,1.6)],
 slant:[house(3.3,-.08,.7,'wall')],next:[house(4),house(7,1.6),house(9.4,-1.3)],
 grove:[stump(2),stump(3.7,1.2),stump(5.1,-.7),stump(6,.5)],
 narrow:[house(3,.84,Math.PI/2,'wall'),house(3,-.84,Math.PI/2,'wall')],
 den:[{type:'den',x:3,z:0,r:1.09,h:.91,y:0}],
 blockedLanding:[branch(5,0,Math.PI/2),{type:'tree',x:6.64,z:0,y:0,r:.41,h:5}],
}
let fails=[]
const virtual=obs=>({ground:()=>2,near:()=>obs,support:()=>2})
function test(obs,run,fps=60,direction=1,name='',debug=false){
 const sim=player(virtual(obs)),p=sim.p
 const log=[]
 let penetration=0,waiting=0,stall=0,side=0,prev=0
 const duration=run?9:32
 let time=0
 for(let i=0;i<duration*fps;i++){
  sim.step(1/fps,{forward:direction,turn:0,run})
  time+=1/fps
  if(i%Math.ceil(fps*.25)===0&&debug)log.push([p.x,p.z,p.yaw,p.assist,p.speed,p.hitCount].map(x=>+x.toFixed(2)))
  if((p.travel-prev)*fps<.07)waiting+=1/fps;else waiting=0
  stall=Math.max(stall,waiting);prev=p.travel;side=Math.max(side,Math.abs(p.z))
  for(const [x,r] of shape)for(const b of obs){
   if(p.climb?.ob===b)continue
   penetration=Math.max(penetration,r-distance(b,p.x+Math.cos(p.yaw)*x,p.z-Math.sin(p.yaw)*x))
  }
  if(p.x*direction>12&&!p.assist)break
 }
 if(debug)console.log(log)
 const summary={name,run,fps,x:p.x,z:p.z,yaw:p.yaw,penetration,stall,side,time,hits:p.hitCount}
 if(p.x*direction<11||penetration>.0001||stall>.88||Math.abs(p.yaw)>.14)fails.push(summary)
 if(process.env.VERBOSE)console.log(name,run,[p.x,p.z,p.yaw,stall,side,time].map(x=>+x.toFixed(2)),p.hitCount)
 return summary
}
for(const [name,obs] of Object.entries(cases)){
 if(process.env.ONLY&&process.env.ONLY!==name)continue
 for(const run of [false,true])for(const fps of (process.env.ALL?[15,30,60,120]:[60]))test(obs,run,fps,1,name,!!process.env.ONLY)
}
console.log(fails.length,'failures',fails.slice(0,6))
if(!process.env.ONLY){
 for(const [name,obs] of Object.entries(cases).slice(3,12)){
  const reversed=obs.map(o=>({...o,x:-o.x,dx:-o.dx}))
  test(reversed,false,60,-1,name+'-reverse')
 }
 assert.deepEqual(fails,[])
 const dt=1/60,idle={forward:0,turn:0,run:false}
 for(const run of [false,true]){
  const free=player(virtual([]))
  for(let i=0;i<30;i++)free.step(dt,{...idle,forward:1,turn:1,run})
  console.log(run?'run':'walk','turn during 0.5s',Math.round(free.p.yaw*180/Math.PI))
  assert.ok(free.p.yaw>(run?1:1.26))
  const first=free.p.yaw
  for(let i=0;i<30;i++)free.step(dt,idle)
  assert.ok(free.p.yaw-first<.15)
  const sim=player(virtual(cases.hut))
  for(let i=0;i<120&&!sim.p.assist;i++)sim.step(dt,{...idle,forward:1,run})
  assert.ok(sim.p.assist)
  sim.step(dt,{forward:1,turn:-1,run})
  assert.equal(sim.p.assist,0)
  assert.ok(sim.p.turn<0)
  for(let i=0;i<40;i++)sim.step(dt,idle)
  assert.ok(Math.abs(sim.p.speed)<.002)
 }
 console.log('PASS steering, stopping, obstacles, reverse and override')
}
