import * as T from '../docs/three.module.min.js'
import {buildWorld,player,riverX,bankDistance,water,hash} from '../docs/world.js'
import {camp} from '../docs/seasons.js'
import {campaign,founder} from '../docs/dynasty.js'
import {survival} from '../docs/wildlife.js'
import assert from 'node:assert/strict'
import {writeFileSync} from 'node:fs'
const view=()=>({style:{},classList:{toggle(){}}})
const ui={build:view(),time:view(),arrow:view(),home:view(),veil:view()}
const fixtures={}
function test(save){
 const w=buildWorld(),p=player(w).p,food=survival(),s=food.state,cal=camp(new T.Scene(),w,ui,null,save?.camp)
 const l=save?.life||founder()
 if(save){Object.assign(p,save.player);p.y=w.ground(p.x,p.z);Object.assign(s,save.stats)}
 else{l.age=2;l.paired=true;s.started=true;s.food=90}
 const g=campaign(w,p,s,cal,l)
 const step=(t,action=false)=>{for(let i=0;i<Math.round(t*20);i++){p.clock+=.05;g.step(.05,action&&i===0)}}
 const snapshot=()=>JSON.parse(JSON.stringify(g.snapshot()))
 return {w,p,s,food,g,cal,l,n:l.nature,step,snapshot}
}
for(const [id,kind] of ['salmon','flood','fire','pack'].entries()){
 const {p,w,s,food,g,l,n,step,snapshot}=test()
 assert.ok(n.wait>=32&&n.wait<52)
 s.started=false;const wait=n.wait;step(.2);assert.equal(n.wait,wait)
 s.started=true
 let seed=0
 while(Math.floor(hash(seed,0,932)/4294967296*4)!==id)seed++
 Object.assign(n,{seed,draw:0,wait:0})
 step(.05)
 const e=g.incident
 assert.equal(e?.kind,kind,JSON.stringify(n))
 if(['flood','salmon'].includes(kind))Object.assign(p,{x:riverX(0,-12)-5,z:-12,yaw:0,travel:0})
 if(kind==='fire')p.yaw=Math.atan2(p.z-e.z,e.x-p.x)
 if(kind==='flood')step(20)
 if(kind==='fire')step(8)
 if(kind==='pack')step(3)
 fixtures[kind]=snapshot()
 const again=test(snapshot())
 assert.deepEqual(again.g.incident,e)
 assert.equal(again.w.surge.value,w.surge.value)
 assert.equal(again.n.draw,n.draw)
 if(kind==='salmon'){
  assert.ok(s.salmonRun&&g.stream)
  s.food=1;food.eat('fish',p);assert.equal(s.food,35)
 }else if(kind==='flood'){
  assert.equal(w.surge.value,.42)
  let found=false
  for(let x=riverX(0,-12)-10;x<riverX(0,-12);x+=.05)
   if(w.ground(x,-12)>water&&w.flooded(x,-12)){found=true;assert.ok(w.level(x,-12)>w.ground(x,-12))}
  assert.ok(found)
  p.x=riverX(0,p.z);step(.1);assert.ok(p.swim)
 }else if(kind==='fire'){
  assert.ok(g.fire.radius>1.15)
  Object.assign(l,{born:1,care:100})
  p.x=e.x;p.z=e.z;const before=s.food;step(.5);assert.ok(s.food<before)
  assert.ok(l.care>99.95,'cubs at home avoid fire damage')
  Object.assign(g.family[0],{x:e.x,z:e.z})
  step(.5)
  assert.ok(l.care<99.7,'cub in fire takes damage')
 }else{
  assert.equal(e.wolves.length,3)
  for(const a of e.wolves)Object.assign(a,{x:p.x+2,z:p.z})
  step(.1);assert.equal(g.command,'roar')
  const hp=s.food;step(.25);assert.equal(s.food,hp);assert.ok(g.warning);step(1.25);assert.equal(s.food,hp-5);assert.ok(g.bite)
  step(7,true);assert.equal(l.repelled,3);assert.equal(l.alert,'')
 }
 if(n.active){n.active.elapsed=e.duration-.01;step(.1)}
 assert.equal(g.incident,null);assert.equal(g.fire,null);assert.equal(s.salmonRun,false);assert.equal(w.surge.value,0)
 console.log('PASS',kind)
}
const {p,l,g,s,n,food,step,snapshot}=test()
n.seed=52;n.draw=0
const years=new Set()
for(l.winters=1;l.winters<=4;l.winters++){
 step(.1);years.add(g.event)
 if(s.scarce){
  fixtures.scarce=snapshot()
  s.food=0;food.eat('hare',p);assert.equal(s.food,29*.72)
  s.food=s.meal=0;food.eat('fish',p);assert.equal(s.food,26)
 }
}
assert.equal(years.size,4);assert.ok(fixtures.scarce)
console.log('PASS annual draw, reduced game yield, fish unaffected')
if(process.env.UPDATE_FIXTURES)writeFileSync(new URL('./fixtures24.json',import.meta.url),JSON.stringify(fixtures))
