import {Worker as W} from 'node:worker_threads'
let n=0,worker
globalThis.Worker=class{
 constructor(url){worker=new W(new URL('./perf-worker20.mjs',import.meta.url),{workerData:url})
  worker.on('message',data=>{n++;this.onmessage({data})});worker.on('error',e=>{console.error(e);process.exit(1)})}
 postMessage(d){worker.postMessage(d)}
}
import * as T from '../docs/three.module.min.js'
import {buildWorld,player} from '../docs/world.js'
globalThis.matchMedia=()=>({matches:false})
const {forest}=await import('../docs/forest.js'),{createBear}=await import('../docs/bear.js')
T.TextureLoader.prototype.loadAsync=async()=>new T.Texture()
const renderer={setRenderTarget(){},render(){},capabilities:{getMaxAnisotropy:()=>8,maxTextureSize:4096}}
let scene=new T.Scene(),body=new T.Group(),world=buildWorld(),c=player(world),p=c.p
let now=()=>performance.now()
let t=now()
const paint=await forest(scene,world,renderer)
console.log('init',now()-t)
const cam=new T.PerspectiveCamera(46,1.8,.045,178)
cam.position.set(-4,3,0);cam.lookAt(0,1,0);cam.updateMatrixWorld()
let frames=[]
for(let j=0;j<1200&&n<41;j++){
 p.x=j<4?0:18;p.clock+=.035
 t=now();paint(p,body,cam);frames.push(now()-t);await new Promise(r=>setTimeout(r,16))
}
const bear=createBear(body,new T.Texture()),rel=bear.relative(scene)
bear.detail(true);let sums=[]
for(let j=0;j<120;j++){
 t=now();bear.walk(p,world.support,world.footing)
 rel.update({...p,size:1,tone:1},world,cam)
 sums.push(now()-t)
}
const info=g=>[g.attributes.position.count,(g.index?.count||g.attributes.position.count)/3*(g.instanceCount||1)]
const cost=g=>{let tri=0,calls=0;g.traverseVisible(o=>{if(o.geometry&&o.isMesh){calls++;tri+=info(o.geometry)[1]}});return {calls,tri}}
console.log('stream top ms',frames.sort((a,b)=>b-a).slice(0,10).map(x=>x.toFixed(1)),'bear CPU ms',sums.sort((a,b)=>a-b)[60],cost(body),cost(rel.group))

console.log(n);worker.terminate()
