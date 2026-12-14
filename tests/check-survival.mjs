import * as T from '../docs/three.module.min.js'
import {buildWorld,player,water,waterY,bankDistance,pool,pond} from '../docs/world.js'
import {wildlife,survival} from '../docs/wildlife.js'
import {camp,year,weather} from '../docs/seasons.js'
import assert from 'node:assert/strict'
const w=buildWorld(),controller=player(w),p=controller.p,scene=new T.Scene(),game=wildlife(scene,w)
function view(){return {textContent:'',hidden:false,style:{},classList:{toggle(){}}}}
const ui={build:view(),time:view(),arrow:view(),home:view(),veil:view()}
const calendar=camp(scene,w,ui),idle={forward:0,turn:0,run:false}
const play=(input,dt=.02)=>{
 const busy=calendar(p,input,dt,game.state)
 controller.step(dt,busy||p.hunt||game.state.meal>.32?idle:input)
 game.update(p,dt,busy)
}
for(let i=0;i<800;i++)play({...idle,forward:1,run:true})
console.log('First route',p.x,p.z,game.state)
assert.ok(game.state.game>0&&game.state.fish>0)
const one=pool(0,0),two=pond(0,0)
for(const v of [one,two])assert.ok(w.ground(v.x,v.z)<water-.28&&bankDistance(v.x,v.z)<0)
for(const depth of [.09,.32,.6]){
 const y=waterY(one.x,one.z,6)-depth
 assert.ok(y+.06<waterY(one.x,one.z,6)&&y+.94>waterY(one.x,one.z,6))
}
const empty=year(),stats={started:true,food:90}
empty.step(720,stats)
assert.ok(stats.lost)
const state=survival()
state.state.started=true
state.advance(p,500)
assert.ok(state.state.lost)
const start=player(w),a=start.p,s=survival().state,home=camp(scene,w,ui)
const frame=(input=idle)=>{
 const busy=home(a,input,.02,s)
 start.step(.02,busy?idle:input)
}
const action=()=>frame({...idle,build:true})
function tick(dt,build=false){
 a.clock+=dt
 home(a,{...idle,build},dt,s)
}
const waitJob=()=>{
 for(let i=0;i<520&&a.working;i++)frame()
 assert.ok(!a.working)
}
function walkTo(point,r){
 for(let f=0;f<800;f++){
  const d=Math.hypot(point.x-a.x,point.z-a.z)
  if(d<r)break
  const gap=Math.atan2(a.z-point.z,point.x-a.x)-a.yaw
  const error=Math.atan2(Math.sin(gap),Math.cos(gap))
  frame({...idle,turn:Math.max(-1,Math.min(1,error*3)),forward:Math.abs(error)<.2?1:0})
 }
 for(let i=0;i<25;i++)frame()
 assert.ok(Math.hypot(point.x-a.x,point.z-a.z)<r+.1)
}
action()
for(let i=0;i<152;i++)frame()
const site=w.near(0,0).find(b=>b.type==='den').site
assert.equal(a.denEntrance,site.work)
const partial=site.progress
assert.ok(partial>0&&partial<1)
frame({...idle,forward:-1})
assert.equal(site.progress,partial)
assert.ok(!a.working)
action();waitJob()
assert.equal(site.progress,1)
assert.ok(w.ground(site.x,site.z)-w.support(site.x,site.z)>.94)
assert.equal(ui.build.textContent,'Взять траву')
action();assert.ok(!a.carry&&!a.working)
console.log('grass',site.grass)
walkTo(site.grass,1.3)
action();waitJob()
assert.ok(a.carry)
assert.equal(ui.build.textContent,'Устелить дно')
walkTo(site.work,.62)
action();waitJob()
assert.ok(!a.carry&&ui.build.hidden)
console.log('shelter',ui.home.textContent,ui.build.textContent,ui.time.textContent)
tick(home.calendar.remaining(s)+1)
assert.ok(s.winter&&!s.lost)
tick(60)
assert.equal(weather.season.value.y,1)
tick(.1,true)
tick(3.2)
assert.ok(!s.winter&&s.food===36)
assert.equal(a.denEntrance,site.work)
tick(60)
assert.equal(weather.season.value.z,1)
tick(home.calendar.remaining(s)+60)
assert.equal(weather.season.value.w,1)
tick(home.calendar.remaining(s)+60)
assert.equal(weather.season.value.x,1)
console.log('PASS hunting, fishing, hunger, no shelter, construction, winter sleep, spring, summer, autumn')
