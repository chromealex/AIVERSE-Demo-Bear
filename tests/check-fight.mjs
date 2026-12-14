import * as T from '../docs/three.module.min.js'
import {buildWorld,player} from '../docs/world.js'
import {camp} from '../docs/seasons.js'
import {campaign} from '../docs/dynasty.js'
import {familyScene} from '../docs/family.js'
import assert from 'node:assert/strict'
import {readFileSync} from 'node:fs'
globalThis.matchMedia=()=>({matches:true})
const {createBear,contacts}=await import('../docs/bear.js')
const fixtures=JSON.parse(readFileSync(new URL('./fixtures24.json',import.meta.url)))
const view=()=>({style:{},classList:{toggle(){}}})
const ui={build:view(),time:view(),arrow:view(),home:view(),veil:view()}
const body=new T.Group(),bear=createBear(body,new T.Texture()),camera=new T.PerspectiveCamera()
const world=buildWorld()
function fight(fps,mode){
 const save=structuredClone(fixtures.pack)
 const w=Object.create(world)
 const p=Object.assign(player(w).p,save.player)
 const s=save.stats,l=save.life
 if(mode==='solo'){Object.assign(l,{alert:'wolf',born:1,winters:1,care:100});l.nature.active=null}
 const scene=new T.Scene(),cal=camp(scene,w,ui,null,save.camp),g=campaign(w,p,s,cal,l)
 const render=familyScene(scene,w,bear,g)
 const frame=(action=false)=>{p.clock+=1/fps;g.step(1/fps,action)}
 frame()
 const wolves=mode==='solo'?[g.visitor]:g.incident.wolves
 const a=wolves[0]
 if(mode==='solo'){
  Object.assign(g.family[0],{x:-1.43,z:-1.04})
  Object.assign(a,{x:-1.6,z:-1})
 }else{
  if(mode==='pack')wolves.slice(1).forEach((v,i)=>Object.assign(v,{x:2,z:i?1:-1}))
  else wolves.splice(1)
  Object.assign(a,{x:mode==='counter'?3.32:1.75,z:0})
 }
 if(mode==='wall')w.near=()=>[{x:.91,z:0,r:.15,type:'structure'}]
 frame('swat')
 let rise=0,far=0,recoil=false
 for(let i=0;i<fps*2.7;i++){
  bear.walk(p,w.support,w.ground)
  render(p,camera);scene.updateMatrixWorld(true)
  scene.traverse(o=>assert.ok(o.matrixWorld.elements.every(Number.isFinite)))
  if(p.swat){
   rise=Math.max(rise,...contacts.map(v=>v.y))
   far=Math.max(far,...contacts.map(v=>v.x))
   assert.equal(p.roar||0,0)
  }
  recoil||=!!a.stagger
  frame()
 }
 assert.ok(!p.signal&&!p.swat)
 if(mode==='wall'){assert.equal(l.repelled,0);assert.ok(!a.flee);return}
 assert.ok(a.flee&&recoil&&l.repelled===1,JSON.stringify([fps,mode,l.repelled,a]))
 assert.ok(rise>.6&&far>1.17)
 if(mode==='solo')assert.ok(l.guarded&&!l.alert)
 else if(mode==='pack'){
  assert.equal(l.alert,'pack')
  frame(true)
  for(let i=0;i<fps*7;i++)frame()
  assert.equal(l.repelled,3);assert.equal(l.alert,'')
 }else assert.equal(s.food,90)
 console.log('PASS',fps,mode,rise,far)
}
for(const fps of [15,30,60])for(const mode of ['pack','solo','counter','wall'])fight(fps,mode)
