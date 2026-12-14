import assert from 'node:assert/strict'
import * as T from '../docs/three.module.min.js'
import {buildWorld,water,riverX,iceTop,pond,pool,player} from '../docs/world.js'
import {camp,weather,year} from '../docs/seasons.js'
import {campaign} from '../docs/dynasty.js'
import {wildlife} from '../docs/wildlife.js'
const w=buildWorld(),c=player(w),p=c.p,scene=new T.Scene(),game=wildlife(scene,w)
const view=()=>({style:{},classList:{toggle(){}}})
const ui={build:view(),time:view(),arrow:view(),home:view(),veil:view()}
const calendar=camp(scene,w,ui),idle={forward:0,turn:0,run:false}
const s=game.state,life=campaign(w,p,s,calendar),cal=calendar.calendar
const climate=(index,elapsed)=>{
 Object.assign(cal,{index,elapsed})
 calendar(p,idle,0,s)
}
const lake=pond(0,0),basin=pool(0,0),bed=w.ground(lake.x,lake.z)
const onLake=()=>w.ice(lake.x,lake.z),onShore=()=>w.ice(lake.x+6.6,lake.z)
const river=()=>w.ice(riverX(0,-18),-18)
const chute=()=>w.ice(basin.lip-1.23,basin.z)
climate(0,179)
assert.equal(weather.season.value.y,0)
assert.equal(weather.frost.value.x,0)
assert.equal(onLake(),0)
assert.equal(scene.userData.snow.visible,false)
climate(0,185)
assert.ok(scene.userData.snow.visible&&weather.frost.value.x>0)
assert.equal(weather.season.value.y,0)
assert.equal(onShore(),0)
climate(0,220)
assert.equal(onLake(),0)
assert.equal(onShore(),1)
assert.ok(weather.season.value.y>.3&&weather.season.value.y<.6)
climate(0,232)
assert.equal(onLake(),1)
assert.equal(river(),0)
const before=weather.frost.value.clone()
const restored=camp(new T.Scene(),w,ui,null,JSON.parse(JSON.stringify(calendar.save())))
restored(p,idle,0,s)
assert.ok(before.equals(weather.frost.value))
let last=0
for(let t=0;t<270;t+=.25){
 climate(t<240?0:1,t<240?t:t-240)
 assert.ok(weather.season.value.y>=last)
 assert.ok(weather.season.value.y-last<.01)
 assert.equal(chute(),0)
 last=weather.season.value.y
}
assert.equal(river(),1);assert.equal(onLake(),1)
assert.equal(w.ground(lake.x,lake.z),bed)
assert.equal(w.support(lake.x,lake.z),iceTop)
Object.assign(p,{...lake,y:iceTop,travel:4})
for(let i=0;i<180;i++){
 c.step(.02,{forward:1,turn:0,run:false})
 game.update(p,.02);life.step(.02)
 assert.ok(!p.swim&&p.onIce)
 assert.ok(Math.abs(p.y-iceTop)<.001)
 assert.equal(p.hunt,undefined)
}
assert.ok(p.x>lake.x+3.7)
assert.equal(s.fish,0)
climate(2,0)
assert.equal(river(),0)
assert.ok(onLake()>.8)
climate(2,22)
assert.equal(weather.season.value.y,0)
assert.equal(weather.frost.value.length(),0)
assert.equal(w.support(lake.x,lake.z),bed)
Object.assign(p,lake)
c.step(.02,idle);life.step(.02)
assert.ok(p.swim&&!p.onIce)
const later=year()
Object.assign(later,{years:2,elapsed:104})
later.climate({dynasty:true})
assert.ok(weather.frost.value.x>0&&weather.frost.value.y>0)
console.log('PASS snow onset, banks before ponds before river, open waterfall, gradual thaw, reload, walking on ice, no ice fishing, swimming, later years')
