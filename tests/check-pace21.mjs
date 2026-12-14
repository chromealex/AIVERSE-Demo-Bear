import assert from 'node:assert/strict'
import * as T from '../docs/three.module.min.js'
import {buildWorld,player} from '../docs/world.js'
import {campaign} from '../docs/dynasty.js'
import {camp,weather} from '../docs/seasons.js'
import {survival} from '../docs/wildlife.js'
const w=buildWorld(),p=player(w).p
const view=()=>({style:{},classList:{toggle(){}}})
const ui={build:view(),time:view(),arrow:view(),home:view(),veil:view()}
const c=camp(new T.Scene(),w,ui),idle={forward:0,turn:0,run:false}
const food=survival(),s=food.state,g=campaign(w,p,s,c),a=c.calendar
c(p,idle,60,s)
assert.equal(a.elapsed,0)
assert.match(ui.time.textContent,/12:00/)
s.started=true
for(let t=1;t<=721;t++){
 c(p,idle,1,s); food.advance(p,1)
 if([60,540,585,719,721].includes(t))console.log(t,ui.time.textContent,s.food,weather.frost.value.x)
 if(t===60)assert.match(ui.time.textContent,/11:00/)
 if(t===540)assert.ok(weather.frost.value.x<1e-10)
 if(t===585)assert.ok(weather.frost.value.x>0)
 if(t===719)assert.ok(!s.lost&&s.food>14)
}
assert.ok(s.lost)
Object.assign(s,{lost:false,started:true})
const saved={index:0,elapsed:110,years:2,site:null,stage:'find',collection:0,lining:0}
const restored=camp(new T.Scene(),w,ui,null,saved)
restored(p,idle,0,s)
assert.match(ui.time.textContent,/1:40/)
assert.ok(weather.frost.value.x>0)
Object.assign(a,{years:1,index:2,elapsed:0,home:{}})
for(const expected of [268,264,540,344]){
 assert.equal(a.remaining(s),expected)
 a.step(expected,s)
}
assert.equal(a.years,2)
console.log('PASS first year, needs, old save, later year')
