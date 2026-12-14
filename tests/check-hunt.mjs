import assert from 'node:assert/strict'
import * as T from '../docs/three.module.min.js'
import {buildWorld,player,water} from '../docs/world.js'
import {wildlife} from '../docs/wildlife.js'
globalThis.matchMedia=()=>({matches:process.argv.includes('--touch')})
const {createBear,contacts}=await import('../docs/bear.js')
const world=buildWorld(),body=new T.Group(),bear=createBear(body,new T.Texture())
const idle={forward:0,turn:0,run:false},run={...idle,forward:1,run:true}
const pose=body.children[2].material.uniforms.pose.value
for(const dt of [1/60,.095]){
 for(const deer of [false,true]){
  const controller=player(world),p=controller.p,scene=new T.Scene(),game=wildlife(scene,world)
  const {state}=game,counts=()=>state.game+state.fish
  let count=0,current=null,peak=0,lift=0,opened=0,events=0
  scene.userData.ripple=(x,z,t,s)=>{if(s>=2)events++}
  if(deer){
   // Put a full-size animal just ahead of the player on the approach to the meadow.
   p.x=14;p.z=.8;p.y=world.ground(p.x,p.z);p.travel=14
   game.update(p,dt,true)
   const target=scene.children.find(o=>o.children[0]?.children.some(c=>c.position.y===1.683))
   assert.ok(target)
   target.position.set(15.2,world.ground(15.2,.8),.8)
  }
  for(let i=0;i<(deer?4:14)/dt;i++){
   controller.step(dt,p.hunt||deer?idle:run)
   game.update(p,dt)
   const h=p.hunt
   if(h!==current){
    if(current){
     assert.ok(current.hit&&current.fed&&!current.a.g.visible)
     assert.ok(peak>.25&&opened>.35)
     if(current.fish)assert.ok(lift>.1)
     assert.equal(counts(),++count)
     console.log('PASS',dt,current.type,{peak,lift,opened})
    }
    current=h;peak=lift=opened=0
   }
   if(!h)continue
   body.position.set(p.x,p.y,p.z);body.rotation.set(0,p.yaw,p.tilt,'YXZ')
   bear.walk(p,world.support,world.ground);game.followMouth(p,bear.jaw)
   assert.ok(pose.every(m=>m.elements.every(Number.isFinite)))
   assert.equal(h.a.g.visible,true)
   assert.equal(counts(),count+Number(h.time>=.48))
   peak=Math.max(peak,...contacts.map(c=>c.y))
   opened=Math.max(opened,h.jaw)
   if(!h.fish&&h.contact>.95){
    const at=bear.jaw.localToWorld(new T.Vector3(1.157,.622,0))
    assert.ok(at.y-world.ground(at.x,at.z)>.1)
   }
   if(h.fish&&h.time>.06){
    const at=bear.jaw.localToWorld(new T.Vector3(1.157,.622,0))
    assert.ok(at.distanceTo(h.a.g.position)<.001)
    lift=Math.max(lift,at.y-water)
   }
  }
  assert.equal(count,deer?1:2)
  assert.equal(events,deer?0:1)
  assert.ok(!p.hunt&&!state.meal)
 }
}
