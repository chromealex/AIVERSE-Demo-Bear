import * as T from './three.module.min.js'
import {canopyMap,sunWorld} from './bear.js'
import {animalModel} from './fauna.js'
import {water,bankDistance,randomSeed,hash} from './world.js'
const {sin,cos,hypot,PI}=Math
const place=(q,u,v)=>({x:q.x+u*cos(q.yaw)+v*sin(q.yaw),z:q.z-u*sin(q.yaw)+v*cos(q.yaw)})
// A single instanced draw per material. The depth pass and camera use the
// same world-space anchors as navigation, even after tiles are evicted.
function batch(group,geometry,capacity,options={}){
 const mat=options.isShaderMaterial?options:new T.MeshStandardMaterial({roughness:.89,...options})
 if(!mat.isShaderMaterial)mat.onBeforeCompile=shader=>{
  shader.fragmentShader=shader.fragmentShader.replace('#include <colorspace_fragment>',
   'gl_FragColor.rgb=mix(pow(max(gl_FragColor.rgb,vec3(0.)),vec3(.48)),vec3(.39,.493,.5),1.-exp(-.024*gl_FragCoord.z/gl_FragCoord.w));')
 }
 const mesh=new T.InstancedMesh(geometry,mat,capacity)
 mesh.count=0;group.add(mesh)
 const o=new T.Object3D()
 return (x,y,z,sx,sy,sz,rx,ry,rz,color)=>{
  o.position.set(x,y,z);o.rotation.set(rx,ry,rz);o.scale.set(sx,sy,sz)
  o.updateMatrix()
  mesh.setMatrixAt(mesh.count,o.matrix)
  mesh.setColorAt(mesh.count++,new T.Color(color))
 }
}
function granite(maps){
 return new T.ShaderMaterial({
  uniforms:{...canopyMap,sun:{value:sunWorld},rockMap:maps?.wood||{value:null},grain:maps?.velvet||{value:null}},
  vertexShader:`
   varying vec3 pos,norm,dye;
   void main(){
    vec4 p=modelMatrix*instanceMatrix*vec4(position,1.);
    pos=p.xyz;dye=instanceColor;
    norm=normalize(transpose(inverse(mat3(instanceMatrix)))*normal);
    gl_Position=projectionMatrix*viewMatrix*p;
   }`,
  fragmentShader:`
   varying vec3 pos,norm,dye;
   uniform sampler2D rockMap,grain,grove;
   uniform mat4 groveVP;
   uniform vec3 sun;
   vec3 sampleGranite(vec2 q){
    vec2 uv=.506+.488*abs(fract(q*.5)*2.-1.);
    return textureGrad(rockMap,uv,dFdx(q)*.488,dFdy(q)*.488).rgb;
   }
   void main(){
    vec3 n=normalize(norm);
    vec3 k=pow(abs(n),vec3(4.)); k/=max(.001,k.x+k.y+k.z);
    vec3 p=pos*.56;
    vec3 base=sampleGranite(p.zy)*k.x+sampleGranite(p.xz)*k.y+sampleGranite(p.xy)*k.z;
    vec3 lich=texture2D(grain,pos.xz*.87+pos.yy*.57).rgb;
    float f=dot(base,vec3(.3,.55,.15));
    float vein=sin(pos.y*12.+pos.x*3.-pos.z*2.+3.*sin(pos.x*1.7+pos.z)+lich.r*3.);
    float frost=smoothstep(.04,.7,sqrt(dye.g)+.26*n.y+.52*(lich.g-.2)+.5*(f-.35)+vein*.07);
    vec3 color=mix(vec3(.085,.12,.15)+base*vec3(.81,.91,.98),vec3(.63,.82,.92)*(.67+.66*f),frost);
    color=mix(color,lich*.78,smoothstep(.46,1.08,n.y+lich.g*.4)*(1.-frost));
    vec3 uv=(groveVP*vec4(pos,1.)).xyz*.5+.5;
    float lit=1.-.78*smoothstep(.00045,.0018,uv.z-texture2D(grove,uv.xy).r);
    float diffuse=max(0.,dot(n,sun)+.39*(f-.42));
    vec3 light=vec3(.69,.78,.85)*(.90+.28*n.y)+vec3(1.,.79,.52)*lit*(.14+diffuse);
    float glint=pow(max(0.,dot(n,normalize(sun+normalize(cameraPosition-pos)))),35.);
    vec3 c=color*light*(.88+.12*vein)+.3*lit*frost*glint;
    c=pow(max(c,vec3(0.)),vec3(.78));
    gl_FragColor=vec4(mix(c,vec3(.39,.493,.5),1.-exp(-.024*gl_FragCoord.z/gl_FragCoord.w)),1.);
   }`
 })
}
function grotto(g,q,w,rng,maps){
 const stone=new T.IcosahedronGeometry(1,4),attr=stone.attributes.position
 for(let i=0;i<attr.count;i++){
  const x=attr.getX(i),y=attr.getY(i),z=attr.getZ(i)
  const k=1+.09*sin(6*x+8*y-4*z)+.045*cos(16*z-5*y)+.03*sin(31*y+16*x)
  attr.setXYZ(i,x*k,y*k,z*k)
 }
 stone.computeVertexNormals()
 // Average normals at shared vertices while retaining the fractured silhouette.
 const byPoint=new Map(),normal=stone.attributes.normal
 const group=i=>[attr.getX(i),attr.getY(i),attr.getZ(i)].map(x=>x.toFixed(4)).join(',')
 for(let i=0;i<attr.count;i++){
  const id=group(i)
  if(!byPoint.has(id))byPoint.set(id,new T.Vector3())
  byPoint.get(id).add(new T.Vector3().fromBufferAttribute(normal,i))
 }
 for(let i=0;i<attr.count;i++){
  const n=byPoint.get(group(i)).normalize()
  normal.setXYZ(i,n.x,n.y,n.z)
 }
 const rock=batch(g,stone,86,granite(maps))
 const ice=batch(g,new T.ConeGeometry(1,1,7),110,{roughness:.21,emissive:0x102326})
 const base=w.ground(q.x,q.z),walls=[]
 for(const sign of [-1,1]){
  const center=place(q,0,sign*3.1)
  walls.push({...center,type:'structure',y:base,h:4.7,dx:cos(q.yaw),dz:-sin(q.yaw),half:2.1,r:1.55})
  for(let i=-1;i<=1;i++){
   const {x,z}=place(q,i*2,sign*3.1)
   rock(x,base+.5,z,1.9,3.8+rng(),1.77,.12*sign,q.yaw,.24*rng(),0x46525d)
   rock(x,base+3.45,z,2.1,1.45,2.2,-sign*.32,q.yaw,.12,0x768a96)
   for(let j=0;j<7;j++){
    const a=place(q,i*2+2*rng()-1,sign*(3.7+1.5*rng()))
    const size=.24+rng()
    rock(a.x,w.ground(a.x,a.z),a.z,size,size*.8,size*.83,rng(),rng(),rng(),0x536467)
   }
  }
 }
 for(let i=0;i<5;i++){
  const {x,z}=place(q,i-2,0)
  rock(x,base+4.4,z,1.32,1+rng()*.46,3.37,.1*sin(i),q.yaw,.11,0x7996a1)
  rock(x,base+5.25,z,1.41,.7,3.52,.1*sin(i),q.yaw,.12,0xc0d6df)
 }
 for(let i=0;i<96;i++){
  const v=(rng()-.5)*4.8,{x,z}=place(q,(rng()-.5)*6.15,v)
  const h=.3+rng()**2*(.64+.47*Math.abs(v))
  ice(x,base+3.7-h*.5,z,h*.078,h,h*.085,.054*sin(i),i,PI,0x99cad7)
 }
 return walls
}
function reeds(g,q,w,rng){
 const blade=batch(g,new T.CylinderGeometry(.17,1,1,4),2400)
 const head=batch(g,new T.CylinderGeometry(.77,1,1,6),540)
 for(let i=0;i<135;i++){
  const t=rng()*PI*2,r=7.4+rng()*2.2
  const x=q.x+cos(t)*r,z=q.z+sin(t)*r/.75
  if(Math.abs(bankDistance(x,z))>1.5)continue
  for(let j=0;j<16;j++){
   const xx=x+rng()*.9,zz=z+rng()*.9,y=w.ground(xx,zz)
   if(y<water-.44)continue
   const h=.46+rng()*.82,a=(rng()-.5)*.8,b=(rng()-.5)*.8
   blade(xx,y+h*.42,zz,.023,h,.018,a,0,b,j%2?0x83803c:0x536533)
   if(j%5===0)head(xx-.47*h*sin(b),y+h*(.42+.47*cos(a)*cos(b)),zz+.47*h*sin(a)*cos(b),.025,.18,.025,a,0,b,0x6a3819)
  }
 }
 return []
}
export function landmarks(scene,w,game){
 const loaded=new Map(),atlas=game.journeys.atlas
 let buck
 return p=>{
  const active=atlas.trip
  const desired=atlas.sites.filter(q=>hypot(q.x-p.x,q.z-p.z)<64)
  if(active?.placed&&hypot(active.x-p.x,active.z-p.z)<64)desired.push(active)
  const ids=new Set()
  let changed=false
  for(const q of desired){
   if(q.kind!=='ice'&&q.kind!=='marsh')continue
   const id=q.kind+q.x+','+q.z
   ids.add(id)
   if(loaded.has(id))continue
   const group=new T.Group()
   const walls=(q.kind==='ice'?grotto:reeds)(group,q,w,randomSeed(hash(q.x,q.z,831)),scene.userData.digUniforms)
   scene.add(group);loaded.set(id,{group,walls});changed=true
  }
  for(const [id,{group}] of loaded)if(!ids.has(id)){
   scene.remove(group)
   for(const mesh of group.children){mesh.dispose();mesh.geometry.dispose();mesh.material.dispose()}
   loaded.delete(id);changed=true
  }
  if(changed)w.setCliffs([...loaded.values()].flatMap(a=>a.walls))
  const a=active?.animal
  if(buck)buck.g.visible=false
  if(!a||hypot(p.x-a.x,p.z-a.z)>45)return
  buck??=animalModel(scene,'white')
  buck.g.visible=true
  buck.g.position.set(a.x,w.footing(a.x,a.z),a.z)
  buck.g.rotation.y=a.yaw
  buck.body.position.y=.095*a.speed*Math.abs(sin(a.phase))+.009*sin(p.clock*3)
  buck.head.rotation.z=.09*sin(p.clock*1.6)-.28*(1-a.speed)
  buck.head.rotation.y=sin(p.clock)*.3
  for(const {limb,front,s} of buck.legs)limb.rotation.z=.62*a.speed*sin(a.phase+(front?0:PI)+s*.63)
 }
}
