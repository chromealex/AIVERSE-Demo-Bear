import * as T from './three.module.min.js'
import {animalModel} from './fauna.js'
import {dist} from './dynasty.js'
import {randomSeed,bankDistance} from './world.js'
const V=(...v)=>new T.Vector3(...v)
function wolf(scene){
 const {g,head,legs}=animalModel(scene,'wolf')
 g.visible=false
 let previous
 return {g,pose:a=>{
  g.position.set(a.x,a.y,a.z);g.rotation.y=a.yaw
  if(previous!==undefined&&!a.swim&&a.gait>.08)
   scene.userData.tracks?.stride(2,previous,a.phase,a.x,a.z,a.yaw,legs)
  previous=a.phase
  const b=a.attack,t=b?b.elapsed-b.wind:1
  const crouch=t<0?Math.sin(b.elapsed/b.wind*Math.PI*.5):0
  const leap=t>=0&&t<.44?Math.sin(t/.44*Math.PI):0
  const hit=a.stagger,u=hit?.t||0,shock=Math.sin(Math.PI*u),side=hit?.side||0
  g.position.y+=leap*.23-.13*crouch+.22*shock
  g.rotation.y+=side*.45*shock
  g.rotation.x=side*.37*shock
  head.rotation.y=side*.52*shock
  g.rotation.z=-.1*crouch+leap*(.24-t)+shock*(.54-.87*u)
  head.rotation.z=-.2+.07*Math.sin(a.clock*5)-.24*crouch+.23*leap+.39*shock
  for(const {limb,s,f} of legs)limb.rotation.z=s*f*.56*a.gait*Math.sin(6.28*a.phase)+f*(.92*leap-.42*crouch)+shock*(.5*s-.67*f)
 }}
}
function blaze(scene){
 const geo=new T.BufferGeometry(),n=1152
 const points=new T.Float32BufferAttribute(new Float32Array(3*n),3)
 geo.setAttribute('position',points)
 const mat=new T.ShaderMaterial({transparent:true,depthWrite:false,uniforms:{clock:{value:0}},
 vertexShader:`uniform float clock; varying float age;
 void main(){
  vec3 p=position;float seed=dot(p.xz,vec2(57.,419.));
  age=fract(.57*clock+seed);
  p.y+=age*age*(3.7+fract(seed*3.)*3.)+age*.9;
  p.x+=age*age*1.5+.125*sin(seed+clock*5.);
  gl_Position=projectionMatrix*modelViewMatrix*vec4(p,1.);
  gl_PointSize=clamp((327.+age*380.)/gl_Position.w,1.,185.);
 }`,
 fragmentShader:`varying float age;
 void main(){
  float a=1.-smoothstep(.0,.49,length(gl_PointCoord-.5));
  vec3 color=mix(vec3(1.,.75,.22),vec3(.98,.19,.02),smoothstep(.0,.31,age));
  color=mix(color,vec3(.22,.2,.17),smoothstep(.24,.54,age));
  gl_FragColor=vec4(color,a*(1.-age)*.72);
 }`})
 const cloud=new T.Points(geo,mat)
 cloud.frustumCulled=false;cloud.visible=false;scene.add(cloud)
 let old=-1
 return (fire,world,p)=>{
  cloud.visible=!!fire&&dist(fire,p)<52
  if(!cloud.visible){old=-1;return}
  mat.uniforms.clock.value=p.clock
  const radius=Math.ceil(fire.radius*10)/10
  if(old===radius)return
  old=radius
  const rand=randomSeed(43)
  for(let i=0;i<n;i++){
   const a=rand()*6.28,r=radius*Math.sqrt(rand())
   const x=fire.x+r*Math.cos(a),z=fire.z+r*Math.sin(a)
   points.setXYZ(i,x,bankDistance(x,z)<0?-20:world.ground(x,z),z)
  }
  points.needsUpdate=true
 }
}
function claw(scene,m){
 const group=new T.Group()
 const rng=randomSeed(282),verts=[],tones=[],idx=[]
 // Ragged, tapered gouges with a pale rim and a recessed dark edge.
 for(let i=-1;i<=1;i++){
  const length=.41+rng()*.16
  for(let k=0;k<=16;k++){
   const u=k/16,y=.63+u*length+i*.042
   const z=i*.066-.14*u+.066+.014*Math.sin(u*4)+.007*(rng()-.5)
   const size=.023*Math.pow(Math.sin(Math.PI*u),.58)*(.65+.48*rng())
   for(let j=0;j<4;j++){
    const v=z+size*[-1,-.38,.42,1][j]
    const x=Math.sqrt(Math.max(.01,(m.width*1.092)**2-v*v))-.005*Math.abs(j-1)
    const b=[.064,.19,.52,.085][j]*(.63+.49*rng())
    const n=verts.length/3
    verts.push(x,y,v);tones.push(b,b*.705,b*.404)
    if(k&&j)idx.push(n-5,n-4,n,n-5,n,n-1)
   }
  }
 }
 const geo=new T.BufferGeometry()
 geo.setAttribute('position',new T.Float32BufferAttribute(verts,3))
 geo.setAttribute('color',new T.Float32BufferAttribute(tones,3))
 geo.setIndex(idx)
 group.add(new T.Mesh(geo,new T.MeshBasicMaterial({side:T.DoubleSide,vertexColors:true})))
 group.position.set(m.x,m.y,m.z);group.rotation.y=m.yaw;scene.add(group)
 return group
}
export function familyScene(scene,world,bear,game){
 const members=[...game.family,game.visitor,game.partner],pack=[]
 const predator=wolf(scene),wolves=[],marks=[],fire=blaze(scene)
 const shadows=scene.userData.river?.U.herd?.value
 game.ripple=scene.userData.ripple
 return (p,camera)=>{
  predator.g.visible=false
  members.forEach((a,i)=>{
   const near=a.active&&dist(p,a)<46
   if(shadows){
    if(near&&!a.swim&&!a.onBark)shadows[i].set(a.x,a.z,Math.cos(a.yaw)/a.size,-Math.sin(a.yaw)/a.size)
    else shadows[i].set(0,0,0,0)
   }
   if(pack[i])pack[i].group.visible=near&&a.role!=='wolf'
   if(!near)return
   if(a.role==='wolf'){predator.g.visible=true;predator.pose(a)}
   else{
    const model=pack[i]??=bear.relative(scene)
    game.carry?.(a,model.jaw)
    model.update(a,world,camera)
   }
  })
  const trees=game.life.marks
  while(marks.length>trees.length){
   const old=marks.pop();scene.remove(old)
   old.children.forEach(o=>{o.geometry.dispose();o.material.dispose()})
  }
  for(let i=0;i<trees.length;i++){
   if(!marks[i])marks.push(claw(scene,trees[i]))
   marks[i].visible=dist(trees[i],p)<30
  }
  const group=game.incident?.wolves
  if(group)while(wolves.length<group.length)wolves.push(wolf(scene))
  wolves.forEach((model,i)=>{
   const a=group?.[i]
   model.g.visible=!!a?.active&&dist(p,a)<45
   if(model.g.visible)model.pose(a)
  })
  const f=game.fire,burn=scene.userData.river?.U.burn?.value
  if(burn){
   if(f)burn.set(f.x,f.z,world.ground(f.x,f.z),f.radius)
   else burn.w=0
  }
  fire(f,world,p)
 }
}
