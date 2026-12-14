import assert from 'node:assert/strict'
import * as T from '../docs/three.module.min.js'
import {buildWorld,player,pond} from '../docs/world.js'
import {snowTracks} from '../docs/tracks.js'
import {wildlife} from '../docs/wildlife.js'
globalThis.matchMedia=()=>({matches:false})
const {createBear}=await import('../docs/bear.js')
const {familyScene}=await import('../docs/family.js')
const world=buildWorld(),controller=player(world),p=controller.p
const bear=createBear(new T.Group(),new T.Texture()),scene=new T.Scene()
const U={snowpack:{value:0},frost:{value:new T.Vector2()}}
const tracks=scene.userData.tracks=snowTracks(scene,world,U,'')
const [own,others]=scene.children
const kinds=m=>Array.from({length:m.geometry.drawRange.count/96},(_,i)=>m.geometry.attributes.print.getX(i*25))
const climate=(pack,flakes=0,dt=0)=>{
 U.snowpack.value=pack;U.frost.value.x=flakes
 world.setFrost(1,pack);tracks.advance(dt)
}
climate(0)
tracks.stamp(0,0,0,0,1,true)
assert.equal(own.visible,false)
climate(1)
const lake=pond(0,0)
tracks.stamp(lake.x,lake.z,0,0,1,true)
assert.equal(own.visible,false)
function step(forward,run=false){
 controller.step(1/30,{forward,turn:0,run})
 const before=own.geometry.drawRange.count
 bear.walk(p,world.support,world.footing,tracks)
 if(p.climb)assert.equal(own.geometry.drawRange.count,before)
}
for(let j=0;j<90;j++)step(1)
const k=kinds(own)
console.log('Bear',k)
assert.ok(k.includes(0)&&k.includes(1)&&k.length>=8&&k.length<17)
for(let j=0;j<60;j++)step(0)
const len=kinds(own).length
for(let j=0;j<60;j++)step(0)
assert.equal(kinds(own).length,len)
for(let j=0;j<90;j++)step(1,true)
assert.ok(p.landings>0)
climate(1,0,100)
assert.ok(own.visible)
const fill=own.material.uniforms.freshSnow
assert.equal(fill.value,0)
climate(1,.25,20)
assert.equal(fill.value,5)
assert.ok(own.visible)
climate(1,1,22)
assert.equal(own.visible,false)
const hunt=wildlife(scene,world)
for(let i=0;i<170;i++){
 p.clock+=.035
 hunt.update(p,.035,true)
}
const animal=kinds(others)
console.log('Wildlife',animal.length,[...new Set(animal)])
assert.ok([3,4,5].every(n=>animal.includes(n)))
const mother={...p,x:0,z:0,role:'mother',active:true,size:1.04,gait:1,phase:0,swim:false,climb:null}
const wolf={...mother,role:'wolf'}
const family=familyScene(scene,world,bear,{family:[mother],visitor:wolf,partner:{active:false},life:{marks:[]}})
const camera=new T.PerspectiveCamera()
for(let i=0;i<30;i++){
 for(const a of [mother,wolf]){a.phase+=.05;a.x+=.05;a.y=world.footing(a.x,a.z)}
 family(p,camera)
}
const marks=kinds(others)
console.log('Family and wolf',[...new Set(marks)])
assert.ok([0,1,2].every(n=>marks.includes(n)))
climate(0)
assert.ok(!own.visible&&!others.visible)
climate(1)
assert.ok(!others.visible)
console.log('PASS snow only, stillness, steps, jumps, calm and storm, thaw, all animals')
