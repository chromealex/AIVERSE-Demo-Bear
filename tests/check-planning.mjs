import assert from 'node:assert/strict'
import {readFileSync} from 'node:fs'
import * as T from '../docs/three.module.min.js'
import {buildWorld,player} from '../docs/world.js'
import {survival} from '../docs/wildlife.js'
import {camp} from '../docs/seasons.js'
import {campaign} from '../docs/dynasty.js'
import {construction} from '../docs/construction.js'
import {journal} from '../docs/journal.js'

// Exercise the actual HUD handlers and scene objects without a GPU.
class Element {
 children=[]
 style={}
 classList={add(){},remove(){},toggle(){}}
 set innerHTML(value){this.lastChild={parentNode:this}}
 setAttribute(){}
 toggleAttribute(){}
 addEventListener(){}
 append(...items){this.children.push(...items)}
 replaceChildren(...items){this.children=items}
 querySelectorAll(){return []}
 focus(){}
 blur(){}
}
const html=readFileSync(new URL('../docs/index.html',import.meta.url),'utf8')
const nodes={}
const $=q=>{
 assert.ok(html.includes('id="'+q.split(' ')[0].slice(1)+'"'),q)
 return nodes[q]??=new Element()
}
globalThis.document={querySelector:$,createElement:()=>new Element(),addEventListener(){}}
globalThis.window={addEventListener(){}}
globalThis.matchMedia=()=>({matches:true})
const scene=new T.Scene(),camera=new T.PerspectiveCamera()
const world=buildWorld(),p=player(world).p,s=survival().state
const cal=camp(scene,world,{build:new Element(),time:new Element(),arrow:new Element(),home:new Element(),veil:new Element()})
const game=campaign(world,p,s,cal)
const control={state:{},release(){}},state=control.state
const canvas=Object.assign(new Element(),{clientWidth:390,clientHeight:844})
const build=construction(scene,world,camera,canvas,p,s,game,cal,control)
const hud=journal(game,p,s,cal,control)
function tick(){
 const input={forward:0,turn:0,interact:state.interact}
 state.interact=false
 build.update(input,.05)
 game.step(.05,input.interact)
 hud()
 build.draw()
}
Object.assign(game.life,{age:3,paired:true})
tick()
assert.equal($('#familyCall').textContent,'Позвать семью')
$('#familyCall').onclick();tick()
assert.equal($('#familyCall').textContent,'Отпустить')
$('#familyCall').onclick();tick()
assert.equal(game.life.following,false)
state.openPlan()
const data=game.life.settlement
data.stock.fill(0)
state.planKey('Digit2')
state.planKey('Enter')
build.draw()
assert.equal(state.planning,true)
$('#plans').children[3].onclick()
$('#place').onclick()
build.draw()
assert.equal($('#orderList').children.length,2,$('#reason').textContent)
assert.equal($('#finishPlan').textContent,'К стройке · 2')
assert.deepEqual($('#stock').children.map(b=>b.lastChild.textContent),['0/2','0/3','0/3'])
$('#orderList').children[1].onclick()
assert.equal(state.planning,false)
Object.assign(p,data.lots[1].work)
tick()
assert.match($('#materialLabel').textContent,/Лежанка/)
assert.match($('#labor').textContent,/Искать/)
$('#labor').onclick();tick();tick()
assert.match($('#materialLabel').textContent,/Ветки/)
console.log('PASS family button, planning controls, order selection and material guidance')
