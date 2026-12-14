const clips={"breaking":[[0.0,0.12612],[0.14696,0.11646]],"falling":[[0.28425,0.56663],[0.87171,0.26996]],"grass":[[1.1625,0.0685],[1.25183,0.104],[1.37667,0.09112],[1.48863,0.06829],[1.57775,0.05729]],"growl":[[1.65587,1.7],[3.37671,1.7]],"hit":[[5.09754,0.10483],[5.22321,0.19367]],"mud":[[5.43771,0.33158],[5.79012,0.45542],[6.26638,0.48],[6.76721,0.48],[7.26804,0.38992]],"snow":[[7.67879,0.18379],[7.88342,0.19171],[8.09596,0.19021],[8.307,0.18725],[8.51508,0.19187]],"soft":[[8.72779,0.23833],[8.98696,0.27571],[9.2835,0.26858]],"splash":[[9.57292,0.7425],[10.33625,0.50204],[10.85913,0.22742],[11.10737,0.74046],[11.86867,0.62175]],"wood":[[12.51125,0.05758],[12.58967,0.05896],[12.66946,0.06167],[12.75196,0.05217],[12.82496,0.06296]]}

// Short local samples share a single decode. The forest and river buses are separate.
import {bankDistance,trail} from './world.js'
export function actions(ctx){
 const bus=ctx.createDynamicsCompressor()
 bus.threshold.value=-16;bus.knee.value=12;bus.ratio.value=3
 bus.attack.value=.008;bus.release.value=.125;bus.connect(ctx.destination)
 let sound
 const last={}
 fetch('./actions.wav').then(r=>r.arrayBuffer()).then(b=>ctx.decodeAudioData(b)).then(b=>sound=b)
  .catch(e=>console.warn('Не загрузились звуки действий',e))
 function play(key,level,rate=1,pan=0,delay=0,cut=7400){
  if(!sound||ctx.state!=='running')return
  const options=clips[key]
  let i=Math.floor(Math.random()*options.length)
  if(i===last[key])i=(i+1)%options.length
  last[key]=i
  const [offset,length]=options[i]
  const src=ctx.createBufferSource(),gain=ctx.createGain(),filter=ctx.createBiquadFilter()
  src.buffer=sound;src.playbackRate.value=rate*(.94+.12*Math.random())
  gain.gain.value=level*(.89+.17*Math.random())
  filter.frequency.value=cut;filter.Q.value=.15
  src.connect(filter).connect(gain)
  if(ctx.createStereoPanner){
   const stereo=ctx.createStereoPanner()
   stereo.pan.value=pan;gain.connect(stereo).connect(bus)
  }else gain.connect(bus)
  src.start(ctx.currentTime+delay,offset,length)
 }
 let previous=-1
 function step(world,p,x,z,side,front,land=false){
  if(!sound||ctx.state!=='running'||p.swim||p.dig)return
  const pair=ctx.currentTime-previous<.052
  previous=ctx.currentTime
  const size=p.size||1,pan=side*.19,rate=1.09-.25*size+.09*p.run
  const power=(land?1.55:.68+.39*p.run)*(.65+.35*size)*(front?1:.84)*(pair?.68:1)
  const ice=world.ice(x,z)>.65
  const y=world.ground(x,z),wet=!ice&&y<world.level(x,z)&&bankDistance(x,z)<3.4
  const snow=!ice&&!wet&&world.footing(x,z)>y+.002
  const path=Math.abs(z-trail(x))<.6
  play('soft',power*(snow?.058:.136),rate*.91,pan,0,500)
  if(wet)play('splash',.27*power,rate*1.35,pan,.009,4500)
  else if(ice)play('wood',.082*power,rate*1.4,pan,.006,2050)
  else if(snow)play('snow',.20*power,rate,pan,.003,5050)
  else{
   play('grass',power*(path?.14:.23),.78*rate,pan,.006,4200)
   if(!path)play('grass',.088*power,.69*rate,pan,.05,3400)
  }
 }
 return {step,
  swipe(hit){
   play('grass',.23,1.56,0,0,3400)
   if(hit){play('soft',.81,.67,0,.012,940);play('hit',.29,.82,0,.019,1450)}
  },
  impact(rock){play(rock?'hit':'wood',.37,.68);play('soft',.48,.77,0,.026,780)},
  hunt(fish){play(fish?'splash':'soft',.53,.85);play(fish?'splash':'grass',.23,.7,.21,.093)},
  dig(wood){play(wood?'wood':'grass',.18,.73);play(wood?'hit':'mud',.21,.97,-.12,.025,3100)},
  timber(fall){play(fall?'falling':'breaking',.46,.63);play(fall?'soft':'breaking',.32,.81,.19,.12,fall?540:3900)},
  voice(type){play('growl',type==='roar'?.54:.3,type==='roar'?.74:1.04,0,0,2550)}
 }
}
