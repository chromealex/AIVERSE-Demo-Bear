import * as T from '../docs/three.module.min.js'
import {buildWorld,player} from '../docs/world.js'
import {camp} from '../docs/seasons.js'
import {spot} from '../docs/den.js'
import assert from 'node:assert/strict'
const view=()=>({style:{},classList:{toggle(){}}}),idle={turn:0,forward:0}
for(let distance of [0,1.4,2.52,4.6]){
 const scene=new T.Scene(),w=buildWorld(),c=player(w),p=c.p,s={started:true,food:55}
 const ui={time:view(),arrow:view(),home:view(),build:view(),veil:view()}
 const cal=camp(scene,w,ui)
 const site=spot(w,p)
 cal.claim(site)
 p.x-=site.dx*distance;p.z-=site.dz*distance;p.yaw=site.yaw
 const step=(input=idle)=>{const busy=cal(p,input,.05,s);c.step(.05,busy?idle:input)}
 step()
 ui.build.onclick()
 step({turn:0,forward:1})
 assert.ok(p.working,s.shelterNote)
 for(let n=0;n<124;n++)step()
 assert.ok(site.progress>0)
 step({...idle,build:true})
 assert.ok(!p.working)
 const prior=site.progress
 step({...idle,build:true})
 for(let n=0;n<180;n++)step()
 assert.equal(site.progress,1)
 console.log('button, moving, paused, B resume',distance,prior,ui.build.textContent)
}
