// Runs the original controller (tools/aiverse/reference/world.js player) on the scripted input and prints one line per frame.
import {buildWorld,player} from '../../tools/aiverse/reference/world.js'
import {inputAt} from './script.mjs'
const frames=+process.argv[2]||3600
const world=buildWorld(),c=player(world),p=c.p
const out=[]
for(let f=0;f<frames;f++){
 c.step(1/60,inputAt(f))
 out.push([p.x,p.z,p.y,p.yaw,p.tilt,p.climb?(p.climb.tree?1:p.climb.jump?3:2):0,p.hitCount,p.snaps].map(v=>+v.toFixed(6)).join(' '))
}
console.log(out.join('\n'))
