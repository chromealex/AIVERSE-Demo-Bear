import {player,shape,distance,buildWorld} from '../docs/world.js'
import {geometryOf} from '../docs/building.js'
const w=buildWorld()
let bad=[],stuck=[],hits=0,ms=0
for(let n=0;n<128;n++){
 const c=player(w),p=c.p
 p.yaw=n/128*Math.PI*2
 let x=0,z=0,still=0,maxStill=0,peaks=0
 for(let i=0;i<30*18;i++){
  const t=performance.now()
  c.step(1/30,{forward:1,turn:0,run:true})
  const d=performance.now()-t
  ms=Math.max(ms,d);if(d>4)peaks++
  if(Math.hypot(p.x-x,p.z-z)>.3){x=p.x;z=p.z;still=0}
  else {still+=1/30;maxStill=Math.max(maxStill,still)}
 }
 if(p.travel<40||maxStill>2)stuck.push([n,...[p.x,p.z,p.yaw,p.travel,maxStill].map(x=>+x.toFixed(2)),p.kind,p.hitCount])
 hits+=p.hitCount
}
console.log('Real forest: 128 routes', {ms,hits,count:stuck.length,stuck:stuck.slice(0,12)})
