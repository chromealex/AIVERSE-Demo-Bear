import {tmpdir} from 'node:os'
import {mkdtempSync} from 'node:fs'
const shaderDir=mkdtempSync(tmpdir()+'/taiga-')
import * as T from '../docs/three.module.min.js'
import {writeFileSync} from 'node:fs'
import {execFileSync} from 'node:child_process'
import assert from 'node:assert/strict'
globalThis.matchMedia=()=>({matches:process.argv.includes('--touch')})
const {createBear,velocity,contacts}=await import('../docs/bear.js')
const {forest}=await import('../docs/forest.js')
const scene=new T.Scene()
const {walk,count,cast,wet:wetCoat}=createBear(scene,new T.Texture())
const mats=scene.children[2].material.uniforms.pose.value
const {buildWorld,player,boom,distance,shape}=await import('../docs/world.js')
const world=buildWorld(),controller=player(world),p=controller.p
let ground=0,penetration=0,lockError=0,last=null
for(let frame=0;frame<2000;frame++){
 controller.step(1/60,{forward:frame<450?1:Math.cos(frame*.013),turn:frame<450?0:Math.sin(frame*.037),run:frame>510})
 walk(p,world.support,world.ground)
 const c=Math.cos(p.yaw),s=Math.sin(p.yaw)
 for(const [x,r] of shape)for(const b of world.near(p.x,p.z)){
  if(p.climb?.ob===b)continue
  penetration=Math.max(penetration,r-distance(b,p.x+c*x,p.z-s*x))
 }
 assert.ok(mats.every(m=>m.elements.every(Number.isFinite)))
 const steps=contacts.filter(p=>Math.abs(p.y)<.00001)
 if(frame<194)ground=Math.max(ground,4-steps.length)
 if(frame===255){assert.equal(p.hitCount,0);assert.equal(p.climb.ob.type,'log')}
 if(frame>80&&frame<202&&last)contacts.forEach((v,i)=>{if(v.y===0&&last[i].y===0)lockError=Math.max(lockError,Math.abs((last[i].x-v.x)+last[i].px-p.x))})
 last=contacts.map(v=>({...v,px:p.x}))
}
console.log({count,minimumStance:4-ground,penetration,lockError,hits:p.hitCount,startingTile:world.patch(0,0).blocks.length})
assert.ok(4-ground>=2 && penetration<.0001)
for(const type of ['tree','rock','log']){
 const ob={type,x:2.4,z:0,y:0,h:2.2,r:.39}
 const w={ground:()=>0,near:()=>[ob]},test=player(w)
 let peak=0
 for(let i=0;i<180;i++){
  test.step(1/60,{forward:1,turn:0,run:true})
  peak=Math.max(peak,test.p.recoil)
 }
 assert.ok(test.p.x>9&&Math.abs(test.p.yaw)<.03)
 assert.equal(peak,0);assert.equal(test.p.hitCount,0)
 // A forced impact under manual steering still triggers a physical reaction.
 const forced=player(w)
 forced.p.speed=4.8;forced.p.x=.66
 for(let i=0;i<20;i++){
  forced.step(1/60,{forward:1,turn:.24,run:true})
  peak=Math.max(peak,forced.p.recoil)
 }
 assert.equal(forced.p.kind,type);assert.ok(peak>.25);assert.equal(forced.p.hitCount,1)
 assert.ok(boom(w,{x:0,y:.7,z:0},{x:4,y:.7,z:0})<1.9)
}
const {findRoute,bankDistance,water,span}=await import('../docs/world.js')
for(const backward of [false,true]){
 const sim=player(world),q=sim.p
 let passedLog=false,perched=false,exited=false,air=false,fast=0
 for(let f=0;f<1700;f++){
  const rest=q.climb?.stage==='perch'
  if(rest&&q.climb.elapsed>.52)perched=true
  const forward=rest&&backward?(perched?-1:0):1
  if(rest&&!backward)perched=true
  const before=q.climb
  sim.step(1/60,{forward,turn:0,run:q.x<6})
  walk(q,world.support,world.ground)
  assert.ok(mats.every(m=>m.elements.every(Number.isFinite)))
  if(q.run>.92&&!contacts.some(p=>p.y<.001))air=true
  fast=Math.max(q.speed,fast)
  if(before&&before!==q.climb){
   if(before.ob.type==='log')passedLog=true
   else if(perched){
    assert.ok(backward?q.x<8:q.x>12)
    exited=true;break
   }
  }
 }
 console.log({passedLog,perched,exited,fast,air,backward})
 assert.ok(passedLog&&perched&&exited&&fast>4.5&&air)
}
// The same route must jump in a sprint, even with a late key release.
for(const fps of [15,30,60,120]){
 const test=player(world),q=test.p
 const jumped=[],cleared=new Set()
 let peak=0
 for(let f=0;f<3.6*fps;f++){
  test.step(1/fps,{forward:1,turn:0,run:true})
  walk(q,world.support,world.ground)
  assert.ok(mats.every(m=>m.elements.every(Number.isFinite)))
  const a=q.climb
  if(!a)continue
  assert.ok(a.jump)
  if(jumped.at(-1)!==a)jumped.push(a)
  peak=Math.max(peak,a.lift)
  if(a.t>.35&&a.t<.65){
   cleared.add(a)
   assert.ok(contacts.every(v=>v.y>.15))
  }
 }
 assert.deepEqual(jumped.map(a=>a.ob.type),['log','rock'])
 assert.equal(cleared.size,2)
 assert.equal(q.landings,2)
 assert.equal(q.hitCount,0)
 assert.ok(peak>1.1&&q.x>13)
}
for(const run of [false,true]){
 const test=player(world),q=test.p
 for(let i=0;i<620&&!q.climb;i++)test.step(1/60,{forward:1,turn:0,run})
 assert.equal(q.climb.ob.type,'log')
 assert.equal(!!q.climb.jump,run)
 if(run){
  for(let i=0;i<120;i++)test.step(1/60,{forward:0,turn:0,run:false})
  assert.equal(q.landings,1)
  assert.equal(q.climb,null)
  assert.ok(q.x>7.5&&q.speed<.001)
 }
}
const blocked=[{type:'log',x:5,z:0,dx:0,dz:1,y1:0,y2:0,y:0,r:.31,h:.62,half:2},
 {type:'tree',x:6.64,z:0,y:0,r:.41,h:5}]
const noSpace=player({ground:()=>0,near:()=>blocked})
for(let i=0;i<310;i++){
 noSpace.step(1/60,{forward:1,turn:0,run:true})
 assert.ok(!noSpace.p.climb)
}
assert.ok(noSpace.p.x>9)
console.log('PASS chained jumps at 15–120 FPS, release, blocked landing, walk')
for(const fps of [15,60,120]){
 const test=player(world),q=test.p
 q.yaw=.92
 for(let f=0;f<3*fps;f++){
  test.step(1/fps,{forward:1,turn:0,run:true})
  assert.ok(!q.climb)
 }
 assert.ok(q.travel>9)
 assert.equal(q.hitCount,0)
}
console.log('PASS sprint detours around tree, walk remains climbable')
for(const release of [false,true]){
 const sim=player(world),q=sim.p
 q.yaw=.92
 let peak=0,stood=false,returned=false
 for(let f=0;f<680;f++){
  sim.step(1/60,{forward:release&&f>180?0:1,turn:0,run:false})
  walk(q,world.support,world.ground)
  assert.ok(mats.every(m=>m.elements.every(Number.isFinite)))
  peak=Math.max(peak,q.y)
  if(q.climb?.tree&&q.tilt>1.55)stood=true
  if(stood&&!q.climb&&q.tilt===0){returned=true;assert.ok(Math.abs(q.y-world.ground(q.x,q.z))<.09)}
 }
 assert.ok(peak>(release?2.4:5)&&stood&&returned)
 console.log({peak,stood,returned,release})
}
for(const fps of [15,60,120]){
 const woods=buildWorld(),controller=player(woods),b=controller.p
 b.yaw=-1.01
 let flex=0
 for(let f=0;f<fps*7;f++){
  controller.step(1/fps,{forward:b.snaps?0:1,turn:0,run:false})
  walk(b,woods.support,woods.ground)
  assert.ok(mats.every(m=>m.elements.every(Number.isFinite)))
  flex=Math.max(flex,b.climb?.flex?.bend||0)
 }
 assert.ok(flex>.4)
 assert.equal(b.snaps,1);assert.equal(b.crashes,1);assert.equal(b.landings,1)
 assert.equal(b.climb,null)
 assert.ok(Math.abs(b.y-woods.ground(b.x,b.z))<.01)
 const cut=woods.broken.get('2.4,3.8')
 assert.ok(cut.done)
 for(const i of [0,90]){
  woods.prune(i,i)
  const trunks=woods.near(2.4,3.8)
  assert.ok(trunks.includes(cut.stump))
  assert.ok(!trunks.some(o=>o.type==='tree'&&o.x===2.4&&o.z===3.8))
  assert.ok(woods.near(cut.log.x,cut.log.z).includes(cut.log))
 }
}
for(const run of [false,true]){
 const woods=buildWorld(),controller=player(woods),b=controller.p;b.yaw=-1.01
 let flex=0
 for(let f=0;f<430;f++){
  controller.step(1/60,{forward:f<237?1:0,turn:0,run})
  flex=Math.max(flex,b.climb?.flex?.bend||0)
 }
 assert.equal(woods.broken.size,0)
 assert.equal(b.climb,null)
 assert.ok(run?b.hitCount===0&&b.travel>12&&flex===0:flex>.1)
}
console.log('PASS thin tree flex, release, sprint, fracture, landing and streaming')
for(let i=-5;i<=5;i++){
 const near=world.patch(i,-i).trees,far=world.patch(i,-i,true).trees
 assert.equal(near.length,far.length)
 near.forEach((v,j)=>{assert.equal(v.x,far[j].x);assert.equal(v.z,far[j].z);assert.equal(v.h,far[j].h)})
}
const starting=JSON.stringify(world.patch(0,0).blocks)
let crossings=0,wet=false,range=[100,-100],seam=0
for(let i=-34;i<=35;i++){
 const x=i*span,z=9*Math.sin(x*.021)
 world.prune(i,Math.floor(z/span))
 world.patch(i,Math.floor(z/span))
 for(let a=0;a<64;a++){
  const u=x+a*.25,h=world.ground(u,z)
  assert.ok(Number.isFinite(h))
  if(a===0)seam=Math.max(seam,Math.abs(h-world.ground(u-.000001,z)))
  const w=bankDistance(u,z)<1&&h<water
  if(!wet&&w)crossings++
  wet=w
  range=[Math.min(h,range[0]),Math.max(h,range[1])]
 }
}
assert.equal(JSON.stringify(world.patch(0,0).blocks),starting)
assert.ok(seam<.00001&&crossings>=8&&range[1]>5)
console.log({metres:70*span,range,seam,crossings})
T.TextureLoader.prototype.loadAsync=async()=>new T.Texture()

let materials=new Set()
function check(scene){
 scene.traverse(m=>{
  if(!m.geometry)return
  for(const a of Object.values(m.geometry.attributes))assert.ok(a.array.every(Number.isFinite))
  const s=m.material
  if(!s.isShaderMaterial||materials.has(s))return
  materials.add(s)
  let prefix='#version 300 es\nprecision highp float;\n#define texture2D texture\n'
  for(const key in s.defines)prefix+='#define '+key+' '+s.defines[key]+'\n'
  prefix+='uniform vec3 cameraPosition;uniform mat4 projectionMatrix,modelViewMatrix,modelMatrix,viewMatrix;\n'
  const vert=prefix+'#define attribute in\n#define varying out\nin vec3 position,normal;in vec2 uv;\n'+s.vertexShader
  const frag=prefix+'#define varying in\nout vec4 fragmentColour;\n#define gl_FragColor fragmentColour\n'+s.fragmentShader
  writeFileSync(shaderDir+'/game.vert',vert)
  writeFileSync(shaderDir+'/game.frag',frag)
  execFileSync('glslangValidator',['-l',shaderDir+'/game.vert',shaderDir+'/game.frag'],{stdio:['ignore','pipe','inherit']})
 })
}
const renderer={setRenderTarget(){},render:check,getDrawingBufferSize:s=>s.set(1280,720),capabilities:{maxSamples:4,getMaxAnisotropy:()=>8,maxTextureSize:4096}}
cast(renderer,new T.Vector3(),0,1)
console.time('forest')
const updateForest=await forest(scene,world,renderer)
const {wildlife,survival}=await import('../docs/wildlife.js')
const testGame=wildlife(scene,world)
const {camp}=await import('../docs/seasons.js')
const view=()=>({style:{},classList:{toggle(){}}})
const denUI={build:view(),time:view(),arrow:view(),home:view(),veil:view()}
const work=camp(scene,world,denUI)
const denBear=player(world).p,stats={started:false}
work(denBear,{forward:0,turn:0,build:true},.01,stats)
for(let i=0;i<93;i++){
 denBear.clock+=.1
 work(denBear,{forward:0,turn:0},.1,stats)
 walk(denBear,world.support,world.ground)
 assert.ok(mats.every(m=>m.elements.every(Number.isFinite)))
}
assert.equal(denUI.build.textContent,'Взять траву')

const testBody=new T.Group(),testCamera=new T.PerspectiveCamera(46,1,.045,178)
const birch=player(world)
birch.p.yaw=-1.01
const geo=scene.children.filter(m=>m.geometry?.attributes.info).map(m=>m.geometry)
const highest=()=>{let high=0
 for(const g of geo){
  const pos=g.attributes.position
  for(let i=0;i<pos.count;i++)if(Math.hypot(pos.getX(i)-2.4,pos.getZ(i)-3.8)<.65&&g.attributes.info.getX(i)===9)
    high=Math.max(high,pos.getY(i))
 }
 return high
}
const original=highest()
const fakeRenderer={...renderer,render(){}}
for(let j=0;j<90;j++){
 const b=birch.p
 birch.step(1/12,{forward:b.snaps?0:1,turn:0,run:false})
 testBody.position.set(b.x,b.y,b.z);testBody.updateMatrixWorld()
 updateForest(b,testBody,testCamera)
}
const stump=highest()
console.log({original,stump})
assert.ok(original>9&&stump>1.7&&stump<2.6)
testCamera.position.set(22,2,4);testCamera.lookAt(31,1,4)
Object.assign(p,{x:29,z:4,y:world.ground(29,4),yaw:0})
testBody.position.set(p.x,p.y,p.z);testBody.updateMatrixWorld()
wetCoat(renderer,testBody,p);testGame.update(p,.016);updateForest(p,testBody,testCamera)
assert.ok(scene.userData.river.active)
check(scene);check(scene.userData.river.layer)
console.timeEnd('forest')
const {makeLens}=await import('../docs/lens.js')
makeLens(renderer,new T.PerspectiveCamera())(scene,new T.Group(),true,.016)
console.log(materials.size+' shaders passed')
