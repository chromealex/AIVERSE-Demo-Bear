import assert from 'node:assert/strict'
import * as T from '../docs/three.module.min.js'
import {buildWorld,player,bankDistance} from '../docs/world.js'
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
const snap=a=>JSON.parse(JSON.stringify(a.game.snapshot()))
const adult=()=>{const init=snap(setup());init.life.age=2;init.stats.started=true;return setup(init)}
let a=adult()
a.game.life.nature.wait=1000 // keep the call available outside combat
a.tick(4800)
assert.ok(!a.game.partner.active&&!a.v.data)
a.tick(320,{forward:1,run:true})
if(!a.game.partner.active){a.p.x+=16;a.tick()}
let q=a.game.partner
console.log('Encounter',a.p.x,a.p.z,q.x,q.z)
assert.ok(a.game.target&&a.game.task.includes('запаху'))
assert.ok(!a.game.life.paired&&!a.cal.site()&&!a.game.life.marks.length)
const origin={x:q.x,z:q.z}
a.tick(1000)
assert.ok(range(origin,q)<8)
a=setup(snap(a))
assert.ok(range(q,a.game.partner)<.2)
q=a.game.partner
const near=(x,z)=>Object.assign(a.p,{x,z,y:a.w.ground(x,z),yaw:Math.atan2(z-q.z,q.x-x)})
near(q.x-5,q.z)
const fixed={...q}
a.tick(140)
assert.ok(range(fixed,q)<.001&&!a.game.life.paired&&a.game.command!=='pair')
near(q.x-2.85,q.z)
a.tick(80)
assert.equal(a.game.command,'pair')
assert.ok(!a.game.life.paired)
import {writeFileSync} from 'node:fs'
if(process.env.QA22)writeFileSync(new URL('./pair-fixture22.json',import.meta.url),JSON.stringify(snap(a)))
a.tick(1,{interact:true})
a.tick(29)
assert.ok(a.game.life.paired&&!a.game.life.search)
assert.equal(q.role,'partner')
assert.equal(a.game.task,'Подготовьте берлогу')
a=setup(snap(a))
assert.equal(a.game.partner.role,'partner')
assert.ok(range(a.game.partner,q)<.15)
near(a.p.x-13,a.p.z)
a.tick(200)
assert.ok(range(a.p,a.game.partner)>7)
a.tick(1,{interact:'call'})
assert.ok(a.game.life.following)
a.tick(200)
assert.ok(range(a.p,a.game.partner)<6)
a.tick(1,{interact:'call'})
assert.equal(a.game.life.following,false)
a.tick(260)
assert.ok(range(a.p,a.game.partner)>7)
const saved=snap(a)
saved.life.partner=undefined
saved.life.settlement.village={people:[{haul:null},{haul:null},{haul:null},{x:a.p.x+2,z:a.p.z,yaw:1.55}],stock:[3,3,3],enabled:false,x:a.p.x,z:a.p.z,yaw:0}
a=setup(saved)
assert.ok(!a.v.data.people&&a.game.partner.role==='partner'&&a.game.partner.active)
assert.ok(a.game.family.every(f=>!f.active))
assert.ok(!a.game.visitor.active)
for(let i=0;i<36;i++){
 const b=adult()
 const center={x:i*3,z:i*4}
 b.v.found()
 Object.assign(b.p,{...center,x:center.x+16,yaw:i*.33})
 b.tick()
 const z=b.game.partner
 assert.ok(z.active&&range(z,b.p)>46&&range(z,b.p)<65)
 assert.ok(bankDistance(z.x,z.z)>.6)
}
console.log("PASS forest search on foot, no summons, 36 locations, no den or marks required, deliberate pairing, follow, legacy saves")
