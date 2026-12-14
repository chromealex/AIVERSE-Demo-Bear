import {pressure} from './journeys.js'
import * as T from './three.module.min.js'
import {animalModel} from './fauna.js'
import {water,waterY,riverIndex,riverX,pool,pond,bankDistance,randomSeed,hash,distance,clamp,smooth} from './world.js'
const {cos,sin,abs,min,max,hypot,PI,floor}=Math,TAU=PI*2
const V=(...a)=>new T.Vector3(...a)
const group=parent=>{const g=new T.Group();parent.add(g);return g}
function mesh(g,shape,material,x=0,y=0,z=0){
 const m=new T.Mesh(shape,material);g.add(m);m.position.set(x,y,z);return m
}
// Several overlapping curtains detach at the ledge. Accelerating streaks,
// foam and ballistic spray share an impact point with the surface eddy.
function waterfall(scene){
 const g=group(scene),clock={value:0},rand=randomSeed(770)
 const curtain=new T.ShaderMaterial({uniforms:{clock},side:T.DoubleSide,transparent:true,depthWrite:false,
  vertexShader:`
   varying vec2 uv0;varying float energy;
   uniform float clock;
   void main(){
    uv0=uv;
    vec3 p=position;
    float t=uv.y;
    float curl=sin(p.z*18.+t*7.-clock*4.)+.47*sin(47.*p.z-clock*7.);
    p.x+=.052*curl*(.2+t);p.z+=.066*sin(clock*4.+p.z*7.)*t*t;
    energy=curl;
    gl_Position=projectionMatrix*modelViewMatrix*vec4(p,1.);
   }`,
  fragmentShader:`
   varying vec2 uv0;varying float energy;
   uniform float clock;
   float hash(vec2 p){return fract(sin(dot(p,vec2(57.31,213.17)))*4123.392);}
   float value(vec2 p){
    vec2 i=floor(p),u=fract(p);u*=u*(3.-2.*u);
    return mix(mix(hash(i),hash(i+vec2(1.,0.)),u.x),mix(hash(i+vec2(0.,1.)),hash(i+1.),u.x),u.y);
   }
   void main(){
    float t=uv0.y;
    vec2 q=vec2(uv0.x+.009*energy,t-clock*.98);
    float chop=value(q*vec2(17.,8.));
    q.x+=.049*t*(chop-.5);
    float grains=value(q*vec2(115.,39.));
    float strand=.59*value(q*vec2(42.,4.))+.41*value(q*vec2(146.,10.));
    float foam=smoothstep(.28,.96,strand+.14*t+.046*energy+.26*(chop-.5)+.39*t*(grains-.5));
    float band=value(vec2(q.x*9.,7.));
    float alpha=smoothstep(.25,.73,band+strand*.41)*(.27+.66*foam);
    alpha*=smoothstep(.0,.114,min(uv0.x,1.-uv0.x)+.126*(grains-.5)*t)*(1.-smoothstep(.92,1.,uv0.y));
    vec3 colour=mix(vec3(.104,.237,.243),vec3(.773,.855,.844),foam);
    colour+=vec3(.118,.067,.002)*smoothstep(.4,.96,uv0.x);
    colour*=.67+.27*chop+.14*grains+.16*t;
    gl_FragColor=vec4(colour,alpha);
   }`})
 for(let j=0;j<4;j++){
  const geo=new T.PlaneGeometry(1,1,55,26)
  const attr=geo.attributes.position,uv=geo.attributes.uv
  for(let n=0;n<attr.count;n++){
   const u=uv.getX(n),t=uv.getY(n),z=j===0?(u-.5)*4.3:(j-2)*1.31+(u-.5)*1.49
   const h=3.75-.19*z*z+.17*cos(z*4)+.051*sin(17*z)+.115*sin(8*z+j)
   attr.setXYZ(n,.92-t*(2.03+.23*j+.21*sin(5*z))+.15*sin(3*z),h-(h+.18)*t*t,z*(.92+.19*t))
  }
  mesh(g,geo,curtain).renderOrder=3+j
 }
 const mist=new T.BufferGeometry()
 mist.setAttribute('position',new T.Float32BufferAttribute(Array.from({length:3900},rand),3))
 const spray=new T.Points(mist,new T.ShaderMaterial({uniforms:{clock},transparent:true,depthWrite:false,
  vertexShader:`
  uniform float clock; varying float opacity;
  void main(){
   float a=fract(position.x+clock*(.75+position.z));
   vec3 p=vec3(-1.32-a*(.4+position.y*1.72),.056+a*(1.-a)*(.68+position.y*3.1),(position.z-.5)*(4.7+a*2.));
   gl_Position=projectionMatrix*modelViewMatrix*vec4(p,1.);
   gl_PointSize=clamp((position.y<.51?248.:23.)/gl_Position.w,1.,76.);
   opacity=(1.-a)*(position.y<.51?.144:.64);
  }`,
  fragmentShader:`varying float opacity;void main(){
   gl_FragColor=vec4(.89,.962,.97,opacity*(1.-smoothstep(.0,.5,length(gl_PointCoord-.5))));
  }`}))
 spray.frustumCulled=false;spray.renderOrder=8;g.add(spray)
 return (p,f)=>{g.position.set(f.lip,water+(p.surge||0),f.z);clock.value=p.clock;g.visible=hypot(f.lip-p.x,f.z-p.z)<52}
}

// The cinematic pass expects display-referred colours for all scene objects.
function painted(options){
 const mat=new T.MeshStandardMaterial(options)
 mat.onBeforeCompile=shader=>{
  shader.fragmentShader=shader.fragmentShader.replace('#include <colorspace_fragment>',
   'gl_FragColor.rgb=pow(max(gl_FragColor.rgb,vec3(0.)),vec3(.48));')
 }
 return mat
}
const coat=painted({vertexColors:true,roughness:.88,side:T.DoubleSide})
const scales=painted({vertexColors:true,roughness:.26,metalness:.18,side:T.DoubleSide})
const materials=new Map()
function paint(col){
 if(!materials.has(col))materials.set(col,painted({color:col,roughness:.78,side:T.DoubleSide}))
 return materials.get(col)
}
const round=new T.SphereGeometry(1,14,10)
function oval(g,x,y,z,l,h,w,c,angle=0){
 const o=mesh(g,round,paint(c),x,y,z)
 o.scale.set(l,h,w);o.rotation.z=angle;return o
}
function loft(g,rows,palette,fish=false){
 const verts=[],colors=[],idx=[],steps=22
 const rand=randomSeed(785)
 for(let i=0;i<rows.length;i++){
  const [x,y,r,w]=rows[i]
  for(let j=0;j<steps;j++){
   let f=j/steps*TAU
   verts.push(x,y+cos(f)*r,sin(f)*w)
   const tone=new T.Color(palette[0]).lerp(new T.Color(palette[1]),smooth(-.71,.56,cos(f))).multiplyScalar(.69+.48*rand())
   if(fish&&cos(f)>.16&&rand()<.16)tone.multiplyScalar(.26)
   colors.push(tone.r,tone.g,tone.b)
   if(i){const a=i*steps+j,b=i*steps+(j+1)%steps;idx.push(a-steps,b-steps,a,b-steps,b,a)}
  }
 }
 const geo=new T.BufferGeometry()
 geo.setAttribute('position',new T.Float32BufferAttribute(verts,3))
 geo.setAttribute('color',new T.Float32BufferAttribute(colors,3));geo.setIndex(idx);geo.computeVertexNormals()
 return mesh(g,geo,fish?scales:coat)
}
function salmon(scene){
 const g=group(scene)
 loft(g,[[-.32,0,.026,.014],[-.21,.012,.054,.035],[-.11,.009,.092,.054],[.062,0,.108,.073],[.212,-.008,.076,.055],[.28,-.022,.035,.031],[.323,-.023,.004,.002]],[0xffb781,0x293f3c],true)
 const tail=group(g);tail.position.x=-.30
 function fin(parent,pts,color){
  const geo=new T.BufferGeometry()
  geo.setAttribute('position',new T.Float32BufferAttribute(pts,3))
  geo.setIndex([0,1,2,2,3,0]);geo.computeVertexNormals();mesh(parent,geo,paint(color))
 }
 for(let s of [-1,1]){
  oval(g,.238,.003,.048*s,.014,.014,.009,0x11110c)
  fin(tail,[0,0,0,-.17,.102*s,0,-.133,0,0,-.02,-.008*s,0],0x773b2e)
  fin(g,[.116,-.032,s*.046,.049,-.092,s*.103,-.026,-.074,s*.115,.059,-.05,s*.036],0xc07746)
 }
 fin(g,[-.11,.078,0,-.129,.157,0,-.081,.146,0,.011,.078,0],0x493d32)
 return {g,tail}
}
function animal(scene,deer){
 return animalModel(scene,deer?'deer':'hare')
}

// Time is relative to the instant the paw reaches the prey. The rig, camera
// and prey use the same curves even when a frame skips over contact.
function huntPose(h){
 const t=h.time,higher=h.deer?.48:0
 const pulse=(a,b,c,d)=>smooth(a,b,t)*(1-smooth(c,d,t))
 const hold=pulse(-.24,.02,h.finish-.43,h.finish-.1)
 h.contact=hold
 h.load=pulse(-h.wind,-.31,-.27,-.06)
 h.strike=pulse(-.32,0,.07,.45)
 h.swipe=pulse(-.39,-.18,-.18,0)
 h.reach=pulse(-.35,-.01,.14,.56)+.4*pulse(.14,.56,h.finish-.52,h.finish-.12)
 h.brace=pulse(-.26,.04,h.finish-.49,h.finish-.11)
 h.lift=h.fish?pulse(.1,.55,.92,1.34):0
 h.tug=pulse(.27,.53,.58,.82)+(h.deer?.86*pulse(.9,1.12,1.18,1.44):0)
 h.shake=sin(21*(t-.29))*h.tug
 h.chew=pulse(.62,.85,h.finish-.36,h.finish-.09)*(.5+.5*cos((t-.62)*18))
 h.aim=pulse(-h.wind,-.21,h.finish-.35,h.finish)
 h.view=pulse(-h.wind,-.21,h.finish-.55,h.finish)
 h.jaw=.55*pulse(-.28,-.06,-.04,.09)+hold*(h.fish?.45:.21)+.16*h.chew
 h.bite=h.fish
  ?hold*h.depth-(.26+h.depth*.76)*h.lift+.065*h.chew
  :hold*(.92-higher)-.26*h.tug+.085*h.chew
}

// Keep normal herd materials shared. Only the single captured animal uses
// the fading variants at the end of feeding.
const fades=new WeakMap()
function fadeCatch(g,opacity){
 g.traverse(o=>{
  if(!o.isMesh)return
  if(opacity===1){
   if(o.userData.original){o.material=o.userData.original;delete o.userData.original}
   return
  }
  if(!o.userData.original){
   const src=o.material
   if(!fades.has(src)){
    const m=src.clone()
    if(m.isShaderMaterial)m.uniforms={...src.uniforms,opacity:{value:1}}
    m.onBeforeCompile=src.onBeforeCompile;m.transparent=true
    fades.set(src,m)
   }
   o.userData.original=src;o.material=fades.get(src)
  }
  o.material.opacity=opacity
  if(o.material.isShaderMaterial)o.material.uniforms.opacity.value=opacity
 })
}

function scatter(scene){
 const n=60,rand=randomSeed(82),geo=new T.IcosahedronGeometry(1,0)
 const mat=new T.MeshBasicMaterial({transparent:true,opacity:.86,depthWrite:false})
 const bits=new T.InstancedMesh(geo,mat,n),obj=new T.Object3D()
 const speeds=Array.from({length:n},()=>{
  const a=rand()*TAU,r=.48+rand()*1.7
  return V(r*cos(a),.58+rand()*2.75,r*sin(a))
 })
 scene.add(bits);bits.visible=false;bits.frustumCulled=false
 return h=>{
  const t=h.time,wet=h.fish
  bits.visible=t>=0&&t<.71
  if(!bits.visible)return
  bits.count=wet?n:29
  mat.color.setHex(wet?0xc2ecf6:0x906739)
  mat.opacity=(wet?.81:.98)*(1-smooth(.26,.69,t))
  for(let i=0;i<bits.count;i++){
   const v=speeds[i],s=wet?.008+.003*(i%4):.016+.004*(i%3)
   obj.position.copy(h.point).addScaledVector(v,t*(wet?1:.74))
   obj.position.y+=.04-4.9*t*t
   obj.rotation.set(i+t*13,t*9,i*.7+t*16)
   obj.scale.set(s,wet?s*1.65:s*.29,s*.76)
   obj.updateMatrix();bits.setMatrixAt(i,obj.matrix)
  }
  bits.instanceMatrix.needsUpdate=true
 }
}

export function survival(){
 const state={food:54,fish:0,game:0,started:false,lost:false,meal:0,notice:'',until:0}
 function advance(p,dt){
  if(p.travel>.28)state.started=true
  if(!state.started||state.lost||state.sleeping)return
  state.food=max(0,state.food-dt*(state.drain||1)*((state.winter?.39:.164)+.126*p.run*(1-.08*(state.skills?.stamina||0))+.053*p.gait))
  state.meal=max(0,state.meal-dt)
  if(!state.food)state.lost=true
 }
 function eat(type,p){
  if(state.lost||state.meal>0||p.climb)return false
  const fish=type==='fish',amount=fish?(state.salmonRun?34:26):type==='hare'?29:46,prev=state.food
  if(fish)state.fish++
  else state.game++
  const gain=amount*(state.yield||1)*(state.scarce&&!fish?.72:1)
  state.overflow=max(0,prev+gain-100)
  state.food=min(100,prev+gain);state.meal=1.08
  state.notice=(fish?'Лосось':type==='hare'?'Заяц':'Олень')+'   +'+Math.round(state.food-prev)+'% сытости'
  state.until=p.clock+2.55
  return true
 }
 return {state,advance,eat}
}
export function wildlife(scene,world,ui){
 const {state,advance,eat}=survival(),fall=waterfall(scene)
 const fish=Array.from({length:29},(_,i)=>({...salmon(scene),id:i,cool:0,water:true}))
 // Share all fin and body geometry for the extra migrating shoal.
 const addShoal=()=>{
  const base=fish[0],tail=base.g.children.indexOf(base.tail)
  for(let id=29;id<49;id++){
   const g=base.g.clone()
   g.visible=false;scene.add(g)
   fish.push({id,g,tail:g.children[tail],cool:0,water:true})
  }
 }
 const game=Array.from({length:13},(_,i)=>({...animal(scene,i>=9),id:i,deer:i>=9,active:false,seed:0,cool:0}))
 let activePool='',hunt=0
 const ripple=(x,z,t,s)=>scene.userData.ripple?.(x,z,t,s)
 function place(a,p,initial){
  const rand=randomSeed(hash(a.id,a.seed++,127))
  for(let n=0;n<45;n++){
   const angle=rand()*TAU,r=11+rand()*19
   const x=initial&&a.id===0&&n===0?15.92:p.x+cos(angle)*r
   const z=initial&&a.id===0&&n===0?.8:p.z+sin(angle)*r
   if(state.areas&&pressure(state.areas,{x,z},false)>1.65+a.id*.17)continue
   if(world.flooded(x,z)||bankDistance(x,z)<.62||world.near(x,z).some(b=>distance(b,x,z)<.71))continue
   a.g.position.set(x,world.footing(x,z),z);a.yaw=rand()*TAU
   a.g.rotation.y=a.yaw;a.active=true;a.speed=0;a.phase=0
   return
  }
  a.active=false
 }
 const burst=scatter(scene),mouth=V()
 let targetDistance=Infinity,look=0,focus=0
 function catchAt(p,a,type){
  if(p.hunt||state.lost||state.meal>0||p.climb||p.carry||!state.started||!a.g.visible)return
  const dx=a.g.position.x-p.x,dz=a.g.position.z-p.z
  const side=dx*sin(p.yaw)+dz*cos(p.yaw),front=dx*cos(p.yaw)-dz*sin(p.yaw)
  const isFish=type==='fish'
  if(!state.sharing&&!(isFish&&state.tripFish)&&state.food>85&&(isFish?state.fish:state.game)>0)return
  if(front>.35&&front<5&&abs(side)<.77*front+.23&&front<targetDistance){
   targetDistance=front
   focus=1-smooth(1.6,5,front)
   look=clamp(Math.atan2(side,front),-.57,.57)*focus
  }
  if(front<.19||front>(isFish?1.83:1.55)||abs(side)>(isFish?.76:.58)*(1+.06*(state.skills?.hunting||0))||abs(a.g.position.y-p.y)>1.01)return
  if(isFish&&(bankDistance(p.x,p.z)>.94&&!world.flooded(p.x,p.z)||world.ice(p.x+dx*.7,p.z+dz*.7)>.24))return
  if(world.near(p.x,p.z).some(o=>distance(o,p.x+dx*.7,p.z+dz*.7)<.03))return
  const wind=isFish?.59:.52
  p.hunt={a,type,fish:isFish,deer:a.deer,wind,time:-wind,finish:isFish?1.82:a.deer?2.16:1.81,
   side:side<0?-1:1,offset:clamp(side,-.31,.31),point:a.g.position.clone(),start:a.g.position.clone(),
   rot:a.g.rotation.y,roll:a.g.rotation.z,hop:a.body?.position.y||0,depth:0}
  huntPose(p.hunt)
 }
 function advanceHunt(p,dt){
  const h=p.hunt
  if(!h)return
  const {a,fish,deer,offset,side,point}=h
  const t=h.time+=dt,c=cos(p.yaw),s=sin(p.yaw)
  if(t>=h.finish){
   a.cool=p.clock+(fish?17:31);a.g.visible=false
   fadeCatch(a.g,1)
   if(!fish){
    a.active=false;a.body.rotation.set(0,0,0);a.body.position.set(0,0,0)
   }
   p.hunt=null
   return
  }
  if(!h.hit){
   const f=(deer?1.26:1.11)*(p.size||1)
   point.x=p.x+f*c+offset*s;point.z=p.z-f*s+offset*c
   point.y=fish?waterY(point.x,point.z,p.clock,world.surge.value):world.footing(point.x,point.z)
   h.depth=clamp(((p.y-point.y)/(p.size||1)+.68)*1.78,.09,1)
   if(t>=0){
    h.hit=true
    if(fish)ripple(point.x,point.z,p.clock,2.4)
   }
  }
  huntPose(h)
  burst(h)
  if(!h.fed&&t>=.48){
   h.fed=eat(h.type,p)
   if(fish)ripple(point.x-.18*c,point.z+.18*s,p.clock,1.3)
  }
  const fade=smooth(h.finish-.61,h.finish-.21,t)
  if(fade>0)fadeCatch(a.g,1-fade)
  const grab=smooth(-h.wind,0,t)
  const yaw=p.yaw-side*(deer?1.12:fish?.91:1.36)
  const turn=Math.atan2(sin(yaw-h.rot),cos(yaw-h.rot))
  a.g.rotation.set(0,h.rot+turn*grab,0,'YXZ')
  a.g.position.lerpVectors(h.start,point,grab)
  if(fish){
   a.tail.rotation.y=sin(28*t+a.id)*(.73-.58*smooth(.28,1.3,t))
   a.g.rotation.z=h.roll*(1-grab)+grab*(.18+.26*sin(20*t))*(1-fade)
   a.g.position.y-=.088*grab
   return
  }
  const fall=smooth(-.09,deer?.39:.18,t)
  const low=deer?.277:.132
  const kick=1-smooth(-.14,.28,t)
  const y=deer?.96:.28
  a.g.position.y=world.footing(a.g.position.x,a.g.position.z)
  // Rotate around the ribcage rather than swinging the entire animal about its feet.
  a.body.rotation.x=side*fall*1.48
  a.body.position.z=-y*sin(a.body.rotation.x)
  a.body.position.y=y*(1-cos(a.body.rotation.x))+(low-y)*fall+
   h.hop*(1-grab)+(deer?.08:.22)*sin(PI*grab)+(deer?.02:.085)*h.tug
  a.head.rotation.z=.08-.49*fall
  a.head.rotation.y=-side*.25*fall
  for(const {limb,front,s} of a.legs){
   limb.rotation.z=.69*kick*sin(a.phase+13*(h.wind+t)+(front?0:PI)+s*.37)
    +(front?.68:-.77)*fall
  }
 }
 // Resolve the salmon against the animated muzzle after solving the bear's skeleton.
 function followMouth(p,jaw){
  const h=p.hunt
  if(!h?.fish||h.time<-.18)return
  mouth.set(1.157,.622,0)
  jaw.localToWorld(mouth)
  h.a.g.position.lerp(mouth,smooth(-.18,.06,h.time))
 }
 function update(p,dt,busy=false){
  const time=p.clock,i=riverIndex(p.x,p.z),j=Math.round((p.z-4)/82),f=pool(i,j)
  const lake=pond(Math.round((p.x-68)/108),Math.round((p.z-26)/82))
  fall(p,f);advance(p,dt)
  advanceHunt(p,dt)
  targetDistance=Infinity;focus=look=0
  let nose=15+4*(state.skills?.scent||0)
  state.scent=null
  function scent(x,z,name){
   if(!state.skills)return
   const d=hypot(x-p.x,z-p.z)
   if(d<nose){nose=d;state.scent={x,z,name}}
  }
  if(activePool!==f.id){
   activePool=f.id
   for(const a of fish){a.cool=0;a.water=true}
  }
  if(state.salmonRun&&fish.length===29&&abs(p.x-riverX(i,p.z))<34)addShoal()
  for(const a of fish){
   if(p.hunt?.a===a)continue
   if(a.id>=29&&!state.salmonRun){a.g.visible=false;continue}
   const id=a.id,h=time*(.51+.014*id)+id*3.13
   let x,z,heading,leap=0
   if(id<13){
    // Circle through the plunge pool, then fight the current in little bursts.
    const r=2.2+id%4*.78
    x=f.x+r*cos(h);z=f.z+r*.78*sin(h)+.28*sin(h*3.)
    heading=Math.atan2(-.78*cos(h),-sin(h))
    leap=max(0,(cos(h)-.957)/.043)**1.5*(.53+.24*(id%3))
   }else if(id<23){
    const cycle=(time*.051+id*.103)%1
    z=Math.round(p.z/32)*32+16-32*cycle
    x=riverX(i,z)+1.11*sin(h)
    heading=Math.atan2(1,riverX(i,z-.5)-riverX(i,z+.5))
   }else if(id>=29){
    const lane=(id-29)%4,row=Math.floor((id-29)/4)
    // Upstream in loose groups. Wrap behind the player beyond the visible shoal.
    const delta=22-time*2.35+row*8.8+lane*1.03
    z=delta+44*Math.round((p.z-delta)/44)
    x=riverX(i,z)+(lane-1.5)*.81+.24*sin(h*1.8)
    heading=Math.atan2(1,riverX(i,z-.5)-riverX(i,z+.5))
    leap=.79*max(0,(cos(1.7*h)-.94)/.06)**1.5
   }else{
    x=lake.x+(3+id%4)*cos(h);z=lake.z+(4+id%5)*sin(h)
    heading=-h-PI*.5
   }
   const surface=waterY(x,z,time,world.surge.value),bed=world.ground(x,z)
   const fished=state.areas&&id%5!==0&&!state.salmonRun&&pressure(state.areas,{x,z},true)>1.75+(id%5)*.49
   const visible=!fished&&a.cool<=time&&bed<surface-.18&&hypot(x-p.x,z-p.z)<31&&world.ice(x,z)<.14
   a.g.visible=visible
   if(!visible)continue
   scent(x,z,'Лосось')
   const y=max(bed+.117,surface-.133+.064*sin(h*3.1))+leap
   if(a.water!==(y<surface)){
    ripple(x,z,time,.76);a.water=y<surface
   }
   a.g.position.set(x,y,z);a.g.rotation.set(0,heading+.124*sin(time*10+id),leap>0?clamp(-sin(h)*4,-.92,.92):.062*sin(h*2),'YXZ')
   a.tail.rotation.y=.56*sin(time*13+id)
   if(!busy&&p.travel>.28)catchAt(p,a,'fish')
  }
  let close=Infinity
  for(const a of game){
   if(p.hunt?.a===a)continue
   const v=a.g.position
   if(a.cool>time||state.scarce&&(a.id>=5&&a.id<9||a.id>=11)){a.g.visible=false;continue}
   if(!a.active&&a.retry>time){a.g.visible=false;continue}
   if(!a.active||hypot(v.x-p.x,v.z-p.z)>43){
    place(a,p,a.seed===0)
    if(!a.active)a.retry=time+2+a.id*.17
   }
   a.g.visible=a.active
   if(!a.active)continue
   const dx=v.x-p.x,dz=v.z-p.z,d=hypot(dx,dz)
   scent(v.x,v.z,a.deer?'Олень':'Заяц')
   close=min(close,d)
   if(!busy)catchAt(p,a,a.deer?'deer':'hare')
   if(p.hunt?.a===a)continue
   const fire=state.blaze
   const fleeing=fire&&hypot(v.x-fire.x,v.z-fire.z)<fire.radius+4
   const escape=fleeing||d<(a.deer?7.4:3.26),angle=fleeing?Math.atan2(fire.z-v.z,v.x-fire.x):escape?Math.atan2(-dz,dx)+.23*sin(a.id+time*2):a.yaw+.37*dt*sin(time+a.id)
   const disturbed=state.areas?.find(q=>!q.fish&&q.load>1.65+a.id*.17&&hypot(q.x-v.x,q.z-v.z)<42)
   const migrating=(disturbed||state.migration&&a.deer)&&!escape
   const walk=sin(time*1.35+a.id)>0&&a.id!==0
   const goal=migrating?(disturbed?Math.atan2(disturbed.z-v.z,v.x-disturbed.x):.84+.58*sin(.024*time)+.12*sin(a.id)):angle
   a.yaw+=Math.atan2(sin(goal-a.yaw),cos(goal-a.yaw))*(1-Math.exp(-dt*5.7))
   let pace=escape?(a.deer?4.13:2.41)*(state.migration?1.12:1):migrating?1.37:walk?.46:0
   a.speed+=(pace-a.speed)*(1-Math.exp(-dt*6))
   let x=v.x+a.speed*dt*cos(a.yaw),z=v.z-a.speed*dt*sin(a.yaw)
   if(bankDistance(x,z)<.21||world.near(x,z).some(o=>distance(o,x,z)<(a.deer?.42:.17))){
    a.yaw+=1.38;x=v.x;z=v.z
   }
   const moved=x!==v.x||z!==v.z,previous=a.phase
   v.set(x,world.footing(x,z),z)
   a.g.rotation.y=a.yaw
   a.phase+=a.speed*dt*(a.deer?3.11:6.55)
   if(moved)scene.userData.tracks?.stride(a.deer?3:4,previous/TAU,a.phase/TAU,x,z,a.yaw,a.legs)
   let swing=min(1,a.speed*1.47)
   a.body.position.y=swing*(a.deer?.096:.171)*max(0,sin(a.phase))
   a.head.rotation.z=escape?.077:.19*sin(time*1.67+a.id)-.23
   a.head.rotation.y=.215*sin(time*.8+a.id)
   for(const {limb,front,s} of a.legs)limb.rotation.z=.63*swing*sin(a.phase+(front?0:PI)+s*(a.deer?.63:.26))
  }
  const blend=1-Math.exp(-dt*8)
  p.focus=(p.focus||0)*(1-blend)+focus*blend
  p.look=(p.look||0)*(1-blend)+look*blend
  const done=state.game>0&&state.fish>0
  if(done&&!hunt)hunt=time+5
  const nearWater=bankDistance(p.x,p.z)<1.4||world.flooded(p.x,p.z)
  const label=done?'Охота завершена':state.fish?'Догоните зайца или оленя':state.game?'Поймайте лосося':'Добудьте рыбу и дичь'
  const note=state.until>time?state.notice:p.hunt?'':done&&hunt>time?'Цель выполнена  ·  Продолжайте исследовать лес':nearWater&&(!state.fish||state.food<=85)?(world.ice(p.x,p.z)>.45?'Ищите открытую воду у водопада':'Подойдите к рыбе вплотную'):close<5.4&&(!state.game||state.food<=85)?'Догоните добычу бегом':''
  const goal=state.lost?'Медведь проголодался':label
  if(ui){
   const setText=(el,v)=>{if(el.textContent!==String(v))el.textContent=v}
   if(!state.dynasty)setText(ui.goal,goal)
   setText(ui.fish,state.fish);setText(ui.game,state.game)
   setText(ui.percent,Math.ceil(state.food)+'%')
   ui.bar.style.transform='scaleX('+state.food/100+')'
   ui.panel.classList.toggle('low',state.food<24)
   const message=state.shelterNote||(state.storyUntil>time?state.story:'')||(state.dynasty&&done&&state.until<=time?'':note)
   setText(ui.note,message);ui.note.hidden=!message||state.lost
   if(state.lost&&state.reason&&!state.dynasty){
    ui.over.querySelector('h1').textContent=state.reason
    ui.over.querySelector('p').textContent='До зимы выкопайте нору и устелите дно сухой травой.'
   }
   ui.over.hidden=!state.lost
  }
  return state
 }
 return {state,update,followMouth}
}
