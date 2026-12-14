import {readFileSync} from 'node:fs'
import assert from 'node:assert/strict'
import {player,clamp,damp} from '../docs/world.js'
const js=readFileSync(new URL('../docs/main.js',import.meta.url),'utf8')
const source=js.slice(js.indexOf('function controls()'),js.indexOf('const compass='))
const events={},nodes={}
const $=id=>nodes[id]??={style:{},classList:{add(){},remove(){}},setPointerCapture(){},getBoundingClientRect:()=>({x:0,y:0,width:100,height:100})}
const canvas=$('canvas'),window={addEventListener:(k,fn)=>events[k]=fn},document={querySelectorAll:()=>[],addEventListener(){}}
const {sin,cos,hypot,min,max,exp,PI,abs}=Math
const sound=()=>{}
const make=eval('('+source+')')
const ctx=make()
events.keydown({code:'KeyH',target:{tagName:'CANVAS'},preventDefault(){}})
assert.equal(ctx.read(.016).interact,'call')
assert.equal(ctx.read(.016).interact,false)
const stick=$('#stick')
const event=(clientX,clientY,pointerId=1,buttons=1,pointerType='touch')=>({clientX,clientY,pointerId,buttons,pointerType})
stick.onpointerdown(event(50,14))
assert.equal(ctx.read(.016).run,true)
const right=$('#turnStick')
stick.onpointermove(event(5,14))
assert.equal(ctx.read(.016).turn,0)
right.onpointerdown(event(15,94,2))
let both=ctx.read(.016)
assert.ok(both.run&&both.turn===1&&both.forward===1)
right.onpointermove(event(85,10,2))
both=ctx.read(.016);assert.equal(both.turn,-1);assert.equal(both.forward,1)
stick.onpointerup(event(70,80))
assert.equal(ctx.read(.016).forward,0);assert.equal(ctx.read(.016).turn,-1)
stick.onpointerdown(event(8,78))
right.onpointercancel(event(55,12,2))
assert.ok(ctx.read(.016).forward<-.7);assert.equal(ctx.read(.016).turn,0)
right.onpointerdown(event(15,85,3))
right.onlostpointercapture(event(50,50,2))
assert.equal(ctx.read(.016).turn,1)
events.blur()
assert.equal(ctx.read(.016).turn,0);assert.equal(ctx.read(.016).forward,0)
const sim=player({near:()=>[],ground:()=>2})
const p=sim.p,state=ctx.state,dt=1/60,eating=false,controller=sim
const frame=eval('input=>{'+js.slice(js.indexOf('   const before=p.yaw'),js.indexOf('   hunt.update(p,dt'))+'}')
for(const touch of [false,true]){
 ctx.release();ctx.state.orbit=0;p.yaw=0
 stick.onpointerdown(event(50,26))
 frame(ctx.read(dt))
 const e=event(400,200,2,1,touch?'touch':'mouse')
 canvas.onpointerdown(e)
 canvas.onpointermove({...e,clientX:500})
 canvas.onlostpointercapture(e)
 for(let i=0;i<60;i++)frame(ctx.read(dt))
 assert.ok(Math.abs(p.yaw+(touch?0:.6))<.06)
 console.log(touch?'touch':'mouse',p.yaw)
 const look={...e,buttons:2}
 canvas.onpointerdown(look)
 canvas.onpointermove({...look,clientX:100})
 assert.equal(ctx.read(dt).turn,0)
 canvas.onlostpointercapture(look)
}
console.log('PASS dual sticks, sprint, cancellation, mouse steering and touch free look')
