import assert from 'node:assert/strict'
import {readFileSync,writeFileSync} from 'node:fs'
import * as T from '../docs/three.module.min.js'
import {campaign,succeed,restore} from '../docs/dynasty.js'
import {camp} from '../docs/seasons.js'
import {player,buildWorld} from '../docs/world.js'
const dir=process.env.TAIGA_FIXTURES
const read=name=>JSON.parse(readFileSync(dir+'/'+name+'.json'))
const legacy=read('heir')
delete legacy.life.deed
Object.assign(legacy.life,{alert:'',contested:true})
Object.assign(legacy.stats,{lost:true,reason:'Десять зим позади'})
const saved=structuredClone(legacy)
globalThis.localStorage={getItem:()=>JSON.stringify(saved)}
assert.equal(restore().stats.lost,false)
saved.stats.reason='Зима пришла без укрытия'
assert.equal(restore().stats.lost,true)
delete saved.stats.reason
assert.equal(restore().stats.lost,true)
const view=()=>({style:{},classList:{toggle(){}}})
const ui={build:view(),time:view(),arrow:view(),home:view(),veil:view()}
const w=buildWorld()
function load(save){
 const p=Object.assign(player(w).p,save.player)
 const s=save.stats,l=save.life
 const cal=camp(new T.Scene(),w,ui,null,save.camp)
 const g=campaign(w,p,s,cal,l)
 const tick=()=>g.step(.05)
 tick()
 return {g,p,s,l,tick,cal}
}
const fixtures={legacy,elder:read('elder')}
for(const outlook of ['Неурожайный год','Миграция стад','Засуха','Ранний мороз']){
 const save=read('elder')
 delete save.life.deed
 save.life.nature.outlook=outlook
 const a=load(save)
 const {l,s,p,g,cal,tick}=a
 const deeds=l.deeds||0
 assert.ok(!l.deed.done)
 if(outlook==='Неурожайный год'){
  s.fish+=2;tick()
  assert.match(g.task,/2\/3/)
  const b=load(structuredClone(g.snapshot()))
  assert.match(b.g.task,/2\/3/)
  s.fish++
 }else if(outlook==='Миграция стад'){
  s.game++;tick();assert.match(g.task,/1\/2/);s.game++
 }else if(outlook==='Засуха'){
  p.x=cal.calendar.home.work.x+155;tick()
  assert.ok(l.deed.far&&!l.deed.done)
  Object.assign(p,cal.calendar.home.work)
 }else{
  s.food=90;Object.assign(p,cal.calendar.home.work)
 }
 tick();tick()
 assert.ok(l.deed.done)
 assert.equal(l.deeds,deeds+1)
 const b=load(structuredClone(g.snapshot()))
 assert.equal(b.l.deeds,deeds+1)
 const child=succeed(g.snapshot(),0)
 assert.equal(child.life.history.at(-1).deeds,l.deeds)
 assert.equal(child.life.history.at(-1).winters,12)
 assert.deepEqual(child.camp.site,save.camp.site)
 fixtures.inherit=child
 console.log('PASS',outlook)
}
const {p,s,l,g,cal,tick}=load(read('elder'))
l.marks=[]
for(let i=13;i<=1000;i++){
 cal.calendar.years++;tick();tick()
 assert.equal(l.winters,i)
 assert.equal(l.deed.year,i)
 assert.ok(!s.lost&&s.sleepCost+6<=44&&s.drain<=.6)
}
assert.equal(l.logs.length,16)
fixtures.long=g.snapshot()
writeFileSync(dir+'/fixtures.json',JSON.stringify(fixtures))
console.log('PASS 1000 winters, bounded costs, optional tasks, migration, succession')
