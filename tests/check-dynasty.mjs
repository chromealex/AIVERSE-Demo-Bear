import * as T from '../docs/three.module.min.js'
import {buildWorld,player,pool} from '../docs/world.js'
import {campaign,succeed,founder,dist} from '../docs/dynasty.js'
import {survival,wildlife} from '../docs/wildlife.js'
import {camp} from '../docs/seasons.js'
import {writeFileSync} from 'node:fs'
const fixture=(file,g)=>{if(process.env.TAIGA_FIXTURES)writeFileSync(process.env.TAIGA_FIXTURES+'/'+file+'.json',JSON.stringify(g.snapshot()))}
import assert from 'node:assert/strict'
import {familyScene} from '../docs/family.js'
globalThis.matchMedia=()=>({matches:process.argv.includes('--touch')})
const {createBear}=await import('../docs/bear.js')
const view=()=>({style:{},classList:{toggle(){}}})
const ui={build:view(),time:view(),arrow:view(),home:view(),veil:view()}
const idle={turn:0,run:false,forward:0},dt=.05
const scene=new T.Scene(),camera=new T.PerspectiveCamera(),body=new T.Group()
const bear=createBear(body,new T.Texture());scene.add(body)
let w=buildWorld(),c=player(w),p=c.p,food=survival(),s=food.state,cal=camp(scene,w,ui,bear.jaw)
const g=campaign(w,p,s,cal),l=g.life,render=familyScene(scene,w,bear,g)
l.nature.wait=1000 // scripted story test, incidents exercised separately
const at=(point,dx=0,dz=0)=>{
 p.x=point.x+dx;p.z=point.z+dz;p.y=w.ground(p.x,p.z);p.travel=5
}
const tick=(seconds,input={})=>{
 for(let i=0;i<seconds/dt;i++){
  const busy=cal(p,{...idle,...input},dt,s)
  c.step(dt,idle)
  food.advance(p,dt)
  g.step(dt,input.interact)
  input={}
 }
 render(p,camera);bear.walk(p,w.support,w.ground)
 scene.updateMatrixWorld(true)
 scene.traverse(o=>assert.ok(o.matrixWorld.elements.every(Number.isFinite)))
}
const act=name=>{
 tick(.35)
 assert.equal(g.command,name,g.title+' '+g.task+' '+g.action)
 tick(3.2,{interact:true})
}
tick(.1)
assert.ok(g.family[0].active&&g.family[0].role==='mother')
tick(10,{build:true})
assert.equal(cal.save().stage,'gather')
at(cal.save().site.grass);tick(3,{build:true})
at(cal.save().site.work);tick(5,{build:true})
assert.ok(cal.calendar.home)
assert.ok(food.eat('fish',p));tick(2)
assert.ok(food.eat('hare',p));tick(2)
assert.equal(l.age,2)
assert.ok(!g.partner.active)
assert.equal(succeed(g.snapshot(),0),null)
for(const [x,z] of [[1.7,-2.24],[4.6,3],[11.6,-2.5]]){
 p.yaw=x===1.7?Math.PI/2:0
 at({x,z},-1.97*Math.cos(p.yaw),1.97*Math.sin(p.yaw));act('mark')
}
console.log('marks',l.marks.length,l.alert)
assert.equal(l.marks.length,3)
function defend(){
 assert.ok(l.alert)
 const {x,z}=g.visitor;at({x,z},1.95)
 act('roar')
 assert.equal(l.alert,'')
}
defend();tick(6)
if(!g.partner.active){at(p,-18);tick(1)}
assert.ok(g.partner.active&&g.partner.role==='mate')
assert.ok(dist(g.partner,cal.calendar.home.work)>35)
at(g.partner,2);act('pair')
assert.equal(g.partner.role,'partner')
assert.ok(l.paired)
function sleep(){
 at(cal.calendar.home.work)
 s.food=93
 const before=l.winters
 tick(3.35,{build:true})
 assert.equal(l.winters,before+1)
 assert.equal(cal.calendar.index,2)
 assert.equal(l.following,false)
 // Spring resets the incident timer. Keep this scripted lesson separate from pack tests.
 l.nature.wait=1000
}
sleep()
assert.ok(l.born&&g.family.every(a=>a.role==='cub'&&a.active))
tick(1)
console.log('spring',g.task,l.care)
fixture('cubs',g)
tick(.1,{interact:'call'})
assert.ok(l.following)
const nearby=pool(0,0)
at(nearby);tick(.1)
assert.ok(g.family.every(a=>dist(a,p)>20),'Cubs travel to the lake on foot')
tick(9)
assert.ok(l.swam)
assert.ok(food.eat('fish',p));tick(2)
assert.ok(l.fished)
at({x:1.7,z:-.5});tick(7)
assert.equal(l.alert,'wolf')
defend();assert.ok(l.guarded)
tick(1)
if(l.alert)defend()
tick(3)
assert.ok(food.eat('hare',p));tick(2)
assert.equal(l.feeds,2)
const ob=w.near(0,0).find(a=>a.x===1.7)
at(ob,0,1.66);tick(3)
p.climb={tree:true,ob,rise:1.2}
g.step(dt)
p.climb=null;tick(8)
assert.ok(l.climbed)
console.log('lessons complete',l.logs)
for(let i=1;i<10;i++){
 if(l.alert)defend()
 cal.calendar.elapsed=cal.calendar.length(s)-.01;tick(.2)
 assert.equal(cal.calendar.index,3)
 assert.ok(g.event&&g.event===l.nature.outlook)
 cal.calendar.elapsed=cal.calendar.length(s)-.01;tick(.2)
 assert.equal(cal.calendar.index,0)
 sleep()
 if(i===1)assert.ok(l.grown)
 assert.ok(!s.lost)
}
assert.equal(l.winters,10)
assert.ok(!s.lost&&l.deed.year===10)
assert.ok(!g.task.includes('/10'))
fixture('heir',g)
const snap=JSON.parse(JSON.stringify(g.snapshot()))
if(l.alert)defend()
for(let i=10;i<12;i++){
 cal.calendar.elapsed=cal.calendar.length(s)-.01;tick(.2)
 cal.calendar.elapsed=cal.calendar.length(s)-.01;tick(.2)
 sleep()
 assert.ok(!s.lost&&l.deed.year===i+1)
 if(l.alert)defend()
}
fixture('elder',g)
for(const index of [0,1]){
 const child=succeed(snap,index)
 assert.equal(child.life.generation,2)
 assert.equal(child.life.history[0].winters,10)
 assert.equal(child.life.name,l.cubs[index])
 const world=buildWorld(),fresh=player(world).p
 Object.assign(fresh,child.player)
 const next=camp(new T.Scene(),world,ui,null,child.camp)
 next(fresh,idle,dt,child.stats)
 assert.ok(dist(fresh.denEntrance,snap.camp.site.work)<.01)
 const game=campaign(world,fresh,child.stats,next,child.life)
 game.step(dt)
 assert.equal(game.life.marks.length,3)
 assert.ok(!child.stats.lost&&game.life.winters===0)
}
console.log('PASS den, marks, rival, mate, cubs, feeding, wolf, swimming, tree, annual conditions, 12 winters, two heirs')
