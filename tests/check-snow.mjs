import assert from 'node:assert/strict'
import {buildWorld,pond,trail,iceTop,bankDistance} from '../docs/world.js'
import {year,weather} from '../docs/seasons.js'
const w=buildWorld(),c=year(),lake=pond(0,0),bed=w.ground(lake.x,lake.z)
function climate(index,elapsed){
 Object.assign(c,{index,elapsed})
 c.climate({})
 w.setFrost(weather.frost.value.y,weather.snowpack.value)
}
const pts=[]
for(let x=-15;x<16;x+=.25)for(let z=-12;z<12;z+=.25){
 if(bankDistance(x,z)<1)continue
 pts.push({x,z,base:w.ground(x,z),h:0,line:w.snowLine(x,z),path:Math.abs(z-trail(x))<.4})
}
const mean=(a,key)=>a.reduce((s,p)=>s+p[key],0)/a.length
const depth=p=>w.footing(p.x,p.z)-p.base
const cover=()=>pts.filter(p=>p.line<weather.snowpack.value).length/pts.length
let last=0
for(let t=0;t<=80;t+=2){
 climate(t<60?0:1,t<60?t+180:t-60)
 assert.ok(cover()>=last);last=cover()
 for(const p of pts){
  const h=depth(p)
  assert.ok(h>=p.h&&h<=.150001)
  p.h=h
 }
 if(t%10===0)console.log(t,Math.round(100*last)+'%',(mean(pts,'h')*100).toFixed(2)+' cm')
 if(t===20)assert.ok(last>.01&&last<.4)
 if(t===30)assert.ok(last>.25&&last<.76)
 if(t===40)assert.ok(last>.55&&last<.99)
}
assert.equal(last,1)
assert.ok(mean(pts.filter(p=>p.path),'h')<mean(pts.filter(p=>!p.path),'h')-.02)
assert.equal(w.footing(lake.x,lake.z),iceTop)
assert.equal(w.ground(lake.x,lake.z),bed)
for(const v of [-16,0,16])for(let u=-16;u<16;u+=.25){
 assert.ok(Math.abs(w.snowLine(v-1e-6,u)-w.snowLine(v,u))<1e-5)
 assert.ok(Math.abs(w.snowLine(u,v-1e-6)-w.snowLine(u,v))<1e-5)
}
w.prune(33,-40)
for(const p of pts)assert.equal(depth(p),p.h)
for(let t=0;t<=20;t++){
 climate(2,t)
 for(const p of pts){
  const h=depth(p)
  assert.ok(h<=p.h&&h>=0)
  p.h=h
 }
}
assert.equal(mean(pts,'h'),0)
assert.equal(w.footing(lake.x,lake.z),bed)
console.log('PASS accumulation, trails, water, seams, reload and thaw')
