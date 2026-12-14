import * as T from '../docs/three.module.min.js'
import {buildWorld,player} from '../docs/world.js'
import {camp} from '../docs/seasons.js'
import {campaign} from '../docs/dynasty.js'
import assert from 'node:assert/strict'
import {readFileSync,writeFileSync} from 'node:fs'
const fixtures=JSON.parse(readFileSync(new URL('./fixtures24.json',import.meta.url)))
const view=()=>({style:{},classList:{toggle(){}}})
const ui={build:view(),time:view(),arrow:view(),home:view(),veil:view()}
const w=buildWorld()
function start({solo=false,cover=false}={}){
 const save=structuredClone(fixtures.pack)
 const p=Object.assign(player(w).p,save.player)
 const s=save.stats,l=save.life
 s.protected=cover
 if(solo){Object.assign(l,{alert:'wolf',following:true,born:1,winters:1,care:100});l.nature.active=null}
 const cal=camp(new T.Scene(),w,ui,null,save.camp),g=campaign(w,p,s,cal,l)
 const step=(t,action=false)=>{for(let i=0;i<Math.round(t*60);i++){p.clock+=1/60;g.step(1/60,action&&i===0)}}
 step(.05)
 const foes=solo?[g.visitor]:g.incident.wolves
 if(!solo)foes.splice(1)
 const a=foes[0]
 if(solo){for(const b of g.family)Object.assign(b,{x:-1.43,z:b===g.family[0]?-1.04:1.04});Object.assign(a,{x:-1.43,z:-3.75})}
 else Object.assign(a,{x:2.8,z:0})
 step(.25)
 if(!g.warning)console.log(JSON.stringify([solo,g.family.map(b=>[b.x,b.z,b.active,b.swim,b.role]),a.x,a.z,a.attack,l.alert,s.sleeping]))
 assert.ok(g.warning)
 assert.equal(g.warning.cub,solo)
 return {g,p,s,l,step,a}
}
for(const cover of [false,true]){
 const {p,s,l,g,step,a}=start({cover})
 const hp=s.food
 step(.5);assert.equal(s.food,hp)
 step(.8);assert.equal(s.food,hp-(cover?2:5))
 assert.ok(g.bite&&a.rest>0)
 step(1);assert.equal(s.food,hp-(cover?2:5))
}
{
 const {p,s,g,step}=start()
 const hp=s.food
 p.z+=3;step(1.7)
 assert.equal(s.food,hp);assert.ok(!g.bite)
}
for(const solo of [false,true]){
 const {s,l,g,step}=start({solo})
 const hp=s.food
 step(2,true)
 assert.equal(s.food,hp)
 assert.ok(!g.bite)
 if(solo)assert.ok(l.guarded)
 step(5);assert.equal(l.alert,'')
}
{
 const {s,l,g,step}=start({solo:true})
 const hp=s.food
 step(1.35)
 assert.ok(l.care<94&&g.bite);assert.equal(s.food,hp)
}
console.log('PASS warning, lunge, dodge, cover, cub vs player, roar cancels both attacks')
