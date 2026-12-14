import assert from 'node:assert/strict'
import * as T from '../docs/three.module.min.js'
import {buildWorld,player,pool} from '../docs/world.js'
import {survival} from '../docs/wildlife.js'
import {camp} from '../docs/seasons.js'
import {campaign,succeed} from '../docs/dynasty.js'
import {spot} from '../docs/den.js'
import {settlement,point,range} from '../docs/building.js'
import {siteArt} from '../docs/shelters.js'
const view=()=>({style:{},classList:{toggle(){}}})
const idle={turn:0,forward:0,run:false}
function setup(save){
 const w=buildWorld(),c=player(w),p=c.p,s=survival().state,scene=new T.Scene()
 if(save){Object.assign(p,save.player);p.y=w.ground(p.x,p.z);Object.assign(s,save.stats)}
 const cal=camp(scene,w,{build:view(),time:view(),arrow:view(),home:view(),veil:view()},null,save?.camp)
 const game=campaign(w,p,s,cal,save?.life)
 const sim=settlement(w,p,s,game,cal),art=siteArt(scene,w,sim)
 const tick=(n=1,keys={})=>{
  for(let i=0;i<n;i++){
   const input={...idle,...keys}
   if(sim.dig){input.build=true;sim.dig=false}
   const busy=cal(p,input,.05,s)||sim.update(input,.05)
   c.step(.05,busy?idle:input)
   game.step(.05,false)
  }
  art.update(p)
 }
 tick()
 return {p,w,s,game,cal,sim,tick,art}
}
const aim=kind=>({kind,x:2.7,z:0,yaw:0})
for(const kind of ['wall','roof','bed','store']){
 const {sim,art,tick,p,s,w,game}=setup()
 const yaw=kind==='bed'?-3*Math.PI/4:kind==='roof'?-Math.PI/8:0
 const a=yaw?{kind,yaw,...point({...p,yaw},2.86)}:aim(kind),q=sim.consider(a)
 assert.ok(!q.error,kind+' '+q.error)
 art.show(q);art.show(null)
 assert.equal(sim.commit(a),true)
 tick(35)
 assert.ok(sim.pending().progress>0,kind)
 tick(1,{labor:true})
 assert.ok(!p.working&&!sim.active())
 const partial=sim.pending().progress
 tick(8)
 assert.equal(partial,sim.pending().progress)
 const snapshot=JSON.parse(JSON.stringify(game.snapshot()))
 const copy=setup(snapshot)
 assert.equal(copy.sim.pending().progress,partial)
 copy.tick(1,{labor:true});copy.tick(200)
 assert.equal(copy.sim.pending(),undefined)
 tick(1,{labor:true});tick(180)
 assert.equal(sim.data.lots[0].progress,1)
 assert.equal(w.near(2.7,0).some(o=>o.type==='structure'),kind!=='bed')
 assert.ok(sim.consider(a).error)
 if(kind==='wall'){
  assert.deepEqual(sim.data.stock,[1,4,4])
  assert.equal(sim.consider({...a,z:2.7}).a.snap,true)
 }
 if(kind==='bed'){p.x=a.x;p.z=a.z;sim.benefits();assert.ok(s.resting)}
 if(kind==='roof')assert.ok(s.protected)
 if(kind==='store'){
  s.overflow=30;sim.benefits();assert.equal(sim.data.lots[0].food,30)
  assert.ok(!sim.commit({...a,kind:'remove'}))
  let before=s.food;tick(1,{labor:true});assert.equal(s.food,before+30)
 }
 assert.ok(sim.commit({...a,kind:'remove'}))
 tick()
 assert.deepEqual(sim.data.stock,[3,5,4])
 assert.equal(w.near(2.7,0).some(o=>o.type==='structure'),false)
 console.log(kind,'ok')
}
{
 const {sim,tick,cal,p,w,s,game}=setup()
 const plan=spot(w,p)
 assert.ok(sim.commit({kind:'den',x:plan.x,z:plan.z,yaw:plan.yaw}))
 tick(240);assert.equal(cal.site().progress,1)
 assert.ok(!sim.commit({kind:'bed',...cal.site().work,yaw:0}))
 assert.ok(sim.commit(aim('wall')))
 tick(160)
 assert.equal(s.insulation,4);assert.equal(s.sleepCost,14)
 game.life.grown=true
 assert.equal(succeed(game.snapshot(),0).life.settlement.lots.length,1)
 const water=pool(0,0)
 Object.assign(p,{x:water.x-2,z:water.z})
 assert.match(sim.consider({kind:'bed',x:water.x,z:water.z,yaw:0}).error,/вода/)
 console.log('den, warmth, inheritance ok')
}
{
 const {p,sim,tick,game}=setup()
 const q=sim.nodes[0],prev=sim.data.stock[q.kind]
 p.x=q.x;p.z=q.z
 tick(1,{labor:true});tick(45)
 assert.ok(sim.data.used[q.id]);assert.ok(sim.data.stock[q.kind]>prev)
 assert.ok(!sim.nodes.some(a=>a.id===q.id))
 game.life.winters++
 tick()
 assert.ok(!sim.data.used[q.id])
 console.log('resources ok')
}
