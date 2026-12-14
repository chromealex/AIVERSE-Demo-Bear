import assert from 'node:assert/strict'
import * as T from '../docs/three.module.min.js'
import {buildWorld,player} from '../docs/world.js'
import {survival} from '../docs/wildlife.js'
import {camp} from '../docs/seasons.js'
import {campaign,succeed} from '../docs/dynasty.js'
import {settlement,range} from '../docs/building.js'
import {village} from '../docs/village.js'
import {spot} from '../docs/den.js'
const view=()=>({style:{},classList:{toggle(){}}})
const idle={turn:0,forward:0,run:false}
function setup(save){
 const w=buildWorld(),c=player(w),p=c.p,s=survival().state,scene=new T.Scene()
 if(save){Object.assign(p,save.player);p.y=w.ground(p.x,p.z);Object.assign(s,save.stats)}
 const cal=camp(scene,w,{build:view(),time:view(),arrow:view(),home:view(),veil:view()},null,save?.camp)
 const game=campaign(w,p,s,cal,save?.life)
 const sim=settlement(w,p,s,game,cal),v=game.village=village(w,p,s,game,cal,sim)
 const tick=(n=1,keys={})=>{
  for(let i=0;i<n;i++){
   const input={...idle,...keys}
   if(sim.dig){input.build=true;sim.dig=false}
   const busy=cal(p,input,.05,s)||sim.update(input,.05)
   c.step(.05,busy?idle:input)
   game.step(.05,keys.interact)
  }
 }
 tick()
 return {p,w,s,game,cal,sim,tick,v}
}
let a=setup()
a.v.found()
a.tick(1600)
assert.equal(a.sim.data.lots.length,0)
assert.deepEqual(a.v.team.map(x=>x.role),['mother'])
assert.equal(a.game.partner.active,false)
const oldSave=JSON.parse(JSON.stringify(a.game.snapshot()))
oldSave.life.settlement.village.people=[{haul:0},{haul:null},{haul:2}]
const resumed=setup(oldSave)
assert.ok(!resumed.v.data.people)
assert.deepEqual(resumed.v.data.stock,[2,0,4])
assert.deepEqual(resumed.v.team.map(x=>x.role),['mother'])
assert.ok(!a.sim.pending())
const b=setup()
let plan=spot(b.w,b.p)
assert.ok(b.sim.commit({kind:'den',x:plan.x,z:plan.z,yaw:plan.yaw}))
assert.ok(b.v.data)
let helped=false
for(let i=0;i<160;i++){
 b.tick()
 if(b.cal.help>0)helped=true
}
assert.ok(helped,'digging assistance')
assert.equal(b.cal.site().progress,1)
b.v.toggle()
const old=JSON.stringify(b.sim.data.lots)
b.tick(180)
assert.equal(JSON.stringify(b.sim.data.lots),old)
b.v.toggle()
b.tick(300)
assert.equal(b.sim.data.lots.length,0)
b.game.life.grown=true
const heir=succeed(b.game.snapshot(),0)
assert.equal(heir.life.settlement.village,b.v.data)
const c=setup()
assert.ok(c.sim.commit({kind:'wall',x:2.7,z:0,yaw:0}))
c.tick(2)
c.tick(1,{labor:true})
assert.ok(c.sim.pending())
c.tick(350)
assert.ok(!c.sim.pending(),'mother helps finish project')
assert.deepEqual(c.sim.data.stock,[1,4,4])
const d=setup()
Object.assign(d.game.life,{age:3,paired:true,born:1,winters:1,care:100})
d.v.found()
d.cal.calendar.home={work:{...d.p}}
d.game.life.nature.wait=1000
d.p.x=-55
const seen=new Set()
for(let i=0;i<2500;i++){
 d.tick()
 for(const a of d.v.team){
  if(a.role==='cub')assert.ok(a.haul!==0)
  if(a.dig>0&&a.task.includes('Строит'))seen.add(a.name)
 }
}
console.log('Workers',Array.from(seen))
assert.ok(seen.has('Пара')&&seen.size>1)
assert.ok(!d.sim.data.lots.some(a=>a.kind==='hut'))
const relatives=[d.game.partner,...d.game.family]
assert.ok(relatives.every(a=>range(a,d.v.data)<12))
assert.ok(d.game.life.care>90,'no separation penalty in camp')
assert.equal(d.s.sharing,false)
d.tick(1,{interact:'call'})
assert.ok(d.game.life.following&&relatives.every(a=>!a.onDuty&&range(a,d.p)>30))
d.tick(320)
assert.ok(relatives.every(a=>range(a,d.p)<6))
assert.ok(d.s.sharing)
d.tick(1,{interact:'call'})
assert.ok(!d.game.life.following)
d.tick(650)
assert.ok(relatives.every(a=>a.onDuty&&range(a,d.v.data)<10))
const reloaded=setup(structuredClone(d.game.snapshot()))
assert.ok([reloaded.game.partner,...reloaded.game.family].every(a=>range(a,d.v.data)<10))
d.v.toggle()
d.tick(300)
assert.ok(relatives.every(a=>!a.onDuty&&range(a,d.v.data)<10))
d.v.toggle()
d.game.life.alert='wolf'
d.tick()
assert.ok(d.game.family.every(a=>!a.onDuty))
console.log('PASS family-only camp, legacy supplies, priority help, pause, separate stock, succession, cub safety')
