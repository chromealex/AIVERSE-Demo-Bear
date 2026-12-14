import assert from 'node:assert/strict'
import * as T from '../docs/three.module.min.js'
import {buildWorld,player,pool} from '../docs/world.js'
import {survival,wildlife} from '../docs/wildlife.js'
import {camp} from '../docs/seasons.js'
import {campaign,succeed} from '../docs/dynasty.js'
import {settlement,point} from '../docs/building.js'
import {landmarks} from '../docs/landmarks.js'
import {trails,pressure} from '../docs/journeys.js'

const view=()=>({style:{},classList:{toggle(){}}})
function setup(save){
 const w=buildWorld(),c=player(w),scene=new T.Scene()
 const p=Object.assign(c.p,save?.player),food=survival(),s=Object.assign(food.state,save?.stats)
 const cal=camp(scene,w,{build:view(),time:view(),arrow:view(),home:view(),veil:view()},null,save?.camp)
 const game=campaign(w,p,s,cal,save?.life),l=game.life,j=game.journeys,sim=settlement(w,p,s,game,cal)
 l.age=3;l.paired=true;l.nature.wait=10000
 const draw=landmarks(scene,w,game)
 const tick=(n=1)=>{
  for(let i=0;i<n;i++){p.clock+=.05;game.step(.05)}
  draw(p)
 }
 const at=(q,dx=0,dz=0)=>{p.x=q.x+dx;p.z=q.z+dz;p.y=w.ground(p.x,p.z);tick()}
 tick()
 return {p,w,c,scene,s,j,l,sim,game,tick,at,food}
}
for(const kind in trails){
 let a=setup(),q=a.j.options().find(t=>t.kind===kind)
 assert.ok(a.j.start(q))
 assert.ok(!a.j.start(q))
 a.tick()
 assert.equal(a.game.title,trails[kind].name)
 const stock=a.sim.data.stock.slice()
 a=setup(JSON.parse(JSON.stringify(a.game.snapshot())))
 q=a.j.atlas.trip
 assert.equal(q.kind,kind)
 if(kind==='falls'){
  a.at(q)
  assert.ok(a.s.tripFish)
  a.food.eat('fish',a.p);a.tick()
 }else if(kind==='marsh'){
  a.at(q);assert.equal(q.stage,0)
  a.at(q,10*q.side);assert.equal(q.stage,1)
  a.at(q,-10*q.side);assert.equal(q.stage,1)
  a.at(q);assert.equal(q.stage,2)
  a.at(q,-10*q.side)
 }else if(kind==='stag'){
  a.at(q,-25)
  assert.ok(q.animal)
  a.p.run=1;a.at(q.animal,-6)
  assert.equal(q.animal.hold,0)
  a.p.run=0;a.at(q.animal,-7);a.tick(62)
 }else{
  a.at(q,-20)
  a.at(q)
  assert.equal(a.w.near(q.x,q.z).filter(o=>o.type==='structure').length,2)
 }
 assert.ok(q.back,kind)
 a.scene.updateMatrixWorld(true)
 a.scene.traverse(o=>{
  assert.ok(o.matrixWorld.elements.every(Number.isFinite))
  if(o.isInstancedMesh)assert.ok(o.count>0&&o.count<=o.instanceMatrix.count)
 })
 assert.deepEqual(a.sim.data.stock,stock)
 const copy=setup(structuredClone(a.game.snapshot()))
 copy.at(q.origin);copy.tick(5)
 assert.equal(copy.j.atlas.trip,undefined)
 assert.equal(copy.j.atlas.counts[kind],1)
 assert.deepEqual(copy.sim.data.stock,stock.map((n,i)=>n+trails[kind].reward[i]))
 assert.ok(copy.j.practice[trails[kind].skill]>=20)
 const next=copy.j.options().find(t=>t.kind===kind)
 assert.ok(Math.hypot(next.x-q.x,next.z-q.z)>23)
 copy.j.start(next);copy.j.cancel()
 assert.equal(copy.j.atlas.counts[kind],1)
 console.log('PASS',kind)
}
{
 const a=setup(),{j,p,s,w,game,l,food,tick}=a
 s.started=true;p.run=1
 for(let i=0;i<800;i++){p.travel+=.24;tick()}
 assert.equal(j.levels.stamina,1)
 p.run=0;p.scoops=18;tick()
 assert.equal(j.levels.strength,1)
 j.track();s.scent={x:1,z:0,name:'Заяц'}
 for(let i=0;i<400;i++){p.travel+=.2;tick()}
 assert.equal(j.levels.scent,1);assert.equal(game.task,'Заяц')
 j.track()
 for(let i=0;i<4;i++){s.meal=0;food.eat('hare',p);tick()}
 assert.equal(j.levels.hunting,1)
 const before=pressure(l.atlas.areas,p,false)
 assert.ok(before>3.9)
 assert.equal(pressure(l.atlas.areas,p,true),0)
 assert.equal(pressure(l.atlas.areas,{x:p.x+50,z:p.z},false),0)
 const copy=setup(structuredClone(game.snapshot()))
 assert.equal(copy.j.levels.hunting,1)
 assert.ok(pressure(copy.l.atlas.areas,copy.p,false)>3.8)
 const animals=new T.Scene(),hunt=wildlife(animals,w)
 hunt.state.areas=l.atlas.areas;hunt.update(p,.05,true)
 const herd=()=>animals.children.filter(o=>o.isGroup&&o.visible&&o.children[0]?.isGroup)
 const reduced=herd().length
 assert.ok(reduced<6)
 assert.ok(herd().every(o=>Math.hypot(o.position.x-p.x,o.position.z-p.z)>26))
 game.step(360)
 assert.equal(l.atlas.areas.length,0)
 p.clock+=360;hunt.update(p,.05,true)
 assert.equal(herd().length,13)
 const lake=pool(0,0)
 a.at(lake)
 for(let i=0;i<200;i++){p.travel+=.19;tick()}
 assert.equal(j.levels.swimming,1)
 const snap=game.snapshot()
 snap.life.grown=true;snap.camp.site={work:{x:0,z:0},yaw:0}
 const heir=succeed(snap,0)
 assert.ok(heir.life.atlas&&!heir.life.practice)
 console.log('PASS practice, scent, hunting pressure, recovery, inheritance')
}
{
 const {sim,p,s,w}=setup()
 let site
 for(let i=0;i<80;i++){
  const yaw=i*2.4
  const aim={...point({...p,yaw},3+(i%4)),kind:'hut',yaw}
  if(!sim.consider(aim).error){site=aim;break}
 }
 assert.ok(site&&sim.commit(site))
 const hut=sim.pending()
 Object.assign(p,hut.work)
 for(let i=0;i<170;i++){
  p.working=false
  sim.update({forward:0,turn:0,labor:i===0},.05)
 }
 assert.equal(hut.progress,1)
 s.overflow=21;sim.benefits()
 assert.equal(hut.food,21);assert.ok(s.resting)
 const prev=s.food
 sim.update({forward:0,turn:0,labor:true},.05)
 assert.equal(s.food,prev+21)
 console.log('PASS outpost, rest, food cache')
}
