import * as T from './three.module.min.js'
import {randomSeed} from './world.js'
import {range,types,point} from './building.js'
import {weather} from './seasons.js'
const V=(...a)=>new T.Vector3(...a),{sin,cos,PI,max,abs}=Math
// All timbers, ends, splinters and needles of one structure share one draw.
function parts(kind){
 const positions=[],tints=[],tex=[],indices=[],rand=randomSeed(1471)
 const add=(p,c,u,v,material)=>{
  positions.push(...p.toArray());tints.push(...c);tex.push(u,v,material)
  return positions.length/3-1
 }
 function log(a,b,r,tip=.91){
  const axis=b.clone().sub(a),len=axis.length(),n=axis.normalize()
  const x=V().crossVectors(n,abs(n.y)>.9?V(1,0,0):V(0,1,0)).normalize(),y=V().crossVectors(x,n)
  const sides=r>.052?12:6,shift=rand(),shade=.72+.35*rand()
  const start=positions.length/3
  for(let j=0;j<=4;j++){
   const t=j/4,center=a.clone().lerp(b,t).addScaledVector(y,.14*r*sin(t*PI))
   for(let k=0;k<=sides;k++){
    const f=k*2*PI/sides
    const radius=r*(1-(1-tip)*t)*(1+.058*sin(f*3+shift*12)+.042*rand())
    const p=center.clone().addScaledVector(x,radius*cos(f)).addScaledVector(y,radius*sin(f))
    const br=shade*(.55+.45*(.5+.5*(x.y*cos(f)+y.y*sin(f))))
    const i=add(p,[br,br*.92,br*.8],k/sides+shift,len*t*.83+shift,1)
    if(j&&k)indices.push(i-sides-2,i-1,i,i-sides-2,i,i-sides-1)
   }
  }
  for(const end of [0,1]){
   const base=start+end*4*(sides+1)
   const center=add(end?b:a,[.42,.25,.12],0,0,0)
   for(let i=0;i<=sides;i++){
    const pt=V().fromArray(positions,(base+i)*3)
    const v=add(pt,[.29,.17,.08],0,0,0)
    if(i)indices.push(center,v-1,v)
   }
  }
 }
 function blade(a,b,w,tint){
  const v=V(b.z-a.z,0,a.x-b.x).normalize().multiplyScalar(w)
  const center=a.clone().lerp(b,.5);center.y+=w*.62
  const i=add(a,tint,0,0,0)
  add(center.clone().sub(v),tint,0,0,0);add(b,tint.map(q=>q*1.35),0,0,0);add(center.add(v),tint,0,0,0)
  indices.push(i,i+1,i+2,i,i+2,i+3)
 }
 function thatch(x,y,z,rx,rz,rise,count,green){
  for(let i=0;i<count;i++){
   const d=Math.sqrt(rand()),f=rand()*6.28,dx=d*cos(f),dz=d*sin(f)
   const a=V(x+rx*dx,y+rise*(1-d*d)+rand()*.07,z+rz*dz)
   const angle=f+rand()*1.7,r=.14+rand()*.24,b=(.46+.53*rand())*(.63+.37*(1-d))
   blade(a,a.clone().add(V(r*cos(angle),rand()*.1-.025,r*sin(angle))),green?.048:.018,
    green?[b*.26,b*.32,b*.107]:[b*.64,b*.46,b*.205])
  }
 }
 const shades=[-.97,.97]
 if(kind==='hut'){
  // A low log cabin, open at the front. Build the sill before raising the walls.
  for(const z of shades)log(V(-1.1,.035,z),V(1.11,.04,z),.14)
  for(const x of [-.89,.89])for(const z of shades)log(V(x,-.25,z),V(x,1.13,z),.115)
  thatch(0,.034,0,.81,.87,.09,370,false)
  for(let i=0;i<6;i++){
   const h=.14+i*.164
   for(const z of shades){
    log(V(-1.08,h,z),V(1.1,h+.02,z),.103)
    log(V(-.93,h+.075,z*1.14),V(-.93,h+.075,z*.54),.105)
   }
   log(V(.92,h+.07,-1.13),V(.92,h+.07,1.14),.106)
  }
  for(const x of [-.94,.94]){
   log(V(x,1.064,-1.26),V(x,1.06,1.26),.091)
   for(let j=0;j<5;j++){
    const r=1-.18*j
    log(V(x,1.2+.148*j,-r),V(x,1.2+.148*j,r),.092)
   }
  }
  log(V(-1.33,1.94,0),V(1.23,1.94,0),.108)
  for(const side of [-1,1]){
   for(let j=0;j<17;j++){
    const x=-1.24+.148*j
    log(V(x,1.97,.018*side),V(x,.93,1.32*side),.093)
   }
   for(let j=0;j<800;j++){
    const u=rand(),x=-1.25+2.42*rand(),z=side*u*1.2
    const a=V(x,2.073-.94*u,z),b=.56+rand()*.45
    blade(a,a.clone().add(V((rand()-.5)*.24,-.24-.085*rand(),side*.33)),.091,[b*.235,b*.302,b*.101])
   }
   log(V(-1.26,2,0),V(-1.26,.89,side*1.38),.092)
  }
  thatch(0,2.04,0,1.16,.13,.11,325,true)
 }else if(kind==='wall'){
  for(const z of shades)for(const x of [-.145,.145])log(V(x,-.29,z),V(x,1.08+rand()*.15,z+.024),.058,.76)
  for(let j=0;j<6;j++){
   const h=.053+j*.175
   log(V(0,h,-1.34+.084*rand()),V(.015,h+.03*rand(),1.33-.061*rand()),.104)
  }
  for(const z of shades)for(let k=0;k<4;k++)
   log(V(-.2,.82+k*.033,z-.135),V(-.2,.89+k*.024,z+.129),.019)
  thatch(0,1.02,0,.1,1.13,.052,190,true)
 }else if(kind==='bed'){
  for(let i=0;i<3;i++)thatch(0,.026+i*.034,0,.47,.77,.038,550,i===0)
  for(let i=0;i<21;i++){
   const f=i*PI/10.5,g=f+.45
   log(V(.622*cos(f),.098,.84*sin(f)),V(.616*cos(g),.115,.84*sin(g)),.032,.41)
  }
 }else if(kind==='roof'){
  for(const z of shades){
   log(V(.67,-.29,z),V(.63,.53,z),.11)
   log(V(-.62,-.28,z),V(-.6,1.48,z),.097)
   log(V(-.83,1.43,z),V(.84,.24,z),.089)
  }
  for(let i=0;i<4;i++){
   const x=-.76+i*.5,y=.95-x*.72
   log(V(x,y,-1.29),V(x,y,1.29),.076)
  }
  for(let i=0;i<24;i++){
   const z=-1.24+.106*i
   log(V(-.88,1.71,z),V(.9,.4,z+.03),.056,.74)
  }
  for(let i=0;i<30;i++){
   const x=.74-i*.052,y=1.09-.72*x
   for(let j=0;j<52;j++){
    const z=rand()*2.49-1.25,b=.52+.47*rand()
    blade(V(x,y,z),V(x+.24+rand()*.22,y-.2,z+rand()*.24-.12),.09,[.24*b,.31*b,.12*b])
   }
  }
 }else if(kind==='store'){
  log(V(0,-.045,-.65),V(0,-.045,.65),.37)
  for(let i=0;i<8;i++){
   const f=i*PI/4,g=f+.85
   log(V(.41*cos(f),.18,.56*sin(f)),V(.43*cos(g),.2,.54*sin(g)),.108)
  }
  thatch(0,.26,0,.37,.45,.12,400,false)
  thatch(0,.38,0,.34,.48,.12,470,true)
 }else if(kind==='den'){
  for(let i=0;i<19;i++){
   const f=i*PI/18
   log(V(-1.22,.7*sin(f),1.04*cos(f)),V(1.34,-.15,.85*cos(f)),.165)
  }
  thatch(0,.22,0,1.29,1.19,.56,690,true)
 }else if(kind===0){
  for(let i=0;i<3;i++)log(V(i*.14-.19,.063,-.69+rand()*.19),V(i*.14-.18,.12,.65-rand()*.23),.092)
 }else if(kind===1){
  for(let i=0;i<12;i++){
   const z=rand()-.5
   log(V(-.41,.03,z*.88),V(.53,.07+rand()*.17,z*.27+rand()*.23),.024,.4)
  }
 }else thatch(0,.046,0,.36,.33,.13,340,false)
 const geo=new T.BufferGeometry()
 for(const [key,a] of Object.entries({position:positions,tint:tints,uvm:tex}))geo.setAttribute(key,new T.Float32BufferAttribute(a,3))
 geo.setIndex(indices);geo.computeVertexNormals()
 return geo
}
export function siteArt(scene,world,settlement){
 const bark=scene.userData.shelterMaps?.bark
 const shader=new T.ShaderMaterial({side:T.DoubleSide,uniforms:{bark:{value:bark},...weather,ghost:{value:0}},
 vertexShader:`
  attribute vec3 tint,uvm;varying vec3 color,t;varying float up;
  void main(){
   color=tint;t=uvm;up=abs(normal.y);
   gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.);
  }`,
 fragmentShader:`
  uniform sampler2D bark;uniform vec4 season;uniform float ghost;
  varying vec3 color,t;varying float up;
  void main(){
   vec3 c=color*mix(vec3(1.),texture2D(bark,t.xy).rgb*1.36,t.z);
   c=mix(c,vec3(.69,.78,.85),season.y*up*.8);
   c=mix(c,ghost>0.?vec3(.52,.96,.75):vec3(1.,.31,.17),abs(ghost)*.63);
   gl_FragColor=vec4(c,1.-.32*abs(ghost));
  }`})
 const planned=new T.MeshBasicMaterial({color:0xffdc92,transparent:true,opacity:.28,depthWrite:false})
 const markerGeometry=new T.RingGeometry(.24,.31,28)
 const markerMaterial=new T.MeshBasicMaterial({color:0xffdb8a,side:T.DoubleSide})
 const preview=shader.clone();preview.uniforms.bark.value=bark;preview.uniforms.season=weather.season
 preview.transparent=true;preview.depthWrite=false
 const cache=new Map(),placed=new Map(),piles=new Map()
 const cargo=new Map()
 function geometry(kind){
  if(!cache.has(kind))cache.set(kind,parts(kind))
  return cache.get(kind)
 }
 function create(a,ghost=false){
  const group=new T.Group(),ground=new T.PlaneGeometry(1,1)
  const shadow=new T.Mesh(ground,new T.ShaderMaterial({
   transparent:true,depthWrite:false,
   vertexShader:'varying vec2 q;void main(){q=uv*2.-1.;gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.);}',
   fragmentShader:'varying vec2 q;void main(){gl_FragColor=vec4(.04,.023,.01,.58*(1.-smoothstep(.3,1.,dot(q,q))));}'
  }))
  const d=types[a.kind]
  shadow.scale.set(d?d.depth*2+.32:1,d?d.width*2+.3:1.32,1)
  shadow.rotation.x=-PI*.5;shadow.position.y=.035
  const mesh=new T.Mesh(geometry(a.kind),ghost?preview:shader)
  group.add(mesh,shadow)
  group.position.set(a.x,a.y,a.z);group.rotation.y=a.yaw
  if(d&&a.kind!=='den'){
   const level=(u,v)=>{const q=point(a,u,v);return world.ground(q.x,q.z)}
   group.rotation.order='YXZ'
   group.rotation.z=Math.atan2(level(d.depth,0)-level(-d.depth,0),2*d.depth)
   group.rotation.x=Math.atan2(level(0,-d.width)-level(0,d.width),2*d.width)
  }
  scene.add(group)
  return group
 }
 function discard(g){
  scene.remove(g)
  const [mesh,shade]=g.children
  if(g.userData.own)mesh.geometry.dispose()
  shade.geometry.dispose();shade.material.dispose()
 }
 const lines=new T.BufferGeometry()
 const ring=new T.Line(lines,new T.LineBasicMaterial({depthTest:false,transparent:true,opacity:.95}))
 ring.renderOrder=51;scene.add(ring);ring.visible=false;ring.frustumCulled=false
 let ghost
 function show(check){
  if(ghost)discard(ghost)
  ghost=null;ring.visible=false
  if(!check||check.a.kind==='remove')return
  const a=check.a,d=types[a.kind],ok=!check.error&&check.id===undefined
  ghost=create(a,true)
  preview.uniforms.ghost.value=ok?1:-1
  const points=[]
  for(const [x,z] of [[-1,-1],[1,-1],[1,1],[-1,1],[-1,-1],[-1,-.28],[-1-.36/d.depth,0],[-1,.28]]){
   const q=point(a,d.depth*x,d.width*z)
   points.push(V(q.x,world.ground(q.x,q.z)+.09,q.z))
  }
  lines.setFromPoints(points);ring.material.color.setHex(ok?0x81ffb9:0xff784d);ring.visible=true
 }
 function update(p){
  const lots=settlement.data.lots
  for(const [a,g] of placed)if(!lots.includes(a)){discard(g);placed.delete(a)}
  for(const a of lots){
   let g=placed.get(a)
   const close=range(a,p)<55
   if(!close){
    if(g){discard(g);placed.delete(a)}
    continue
   }
   if(!g){
    g=create(a);placed.set(a,g)
    if(a.progress<1){
     g.children[0].geometry=g.children[0].geometry.clone()
     g.userData.own=true
    }
   }
   g.visible=close
   const mesh=g.children[0]
   if(!a.shared&&!a.paid){
    mesh.material=planned
    if(!g.userData.marker){
     const marker=new T.Mesh(markerGeometry,markerMaterial)
     marker.rotation.x=-PI/2
     marker.position.set(a.work.x,world.ground(a.work.x,a.work.z)+.09,a.work.z)
     g.add(marker);g.worldToLocal(marker.position)
     g.userData.marker=marker
    }
    continue
   }
   if(g.userData.marker){g.remove(g.userData.marker);delete g.userData.marker;mesh.material=shader}
   if(g.userData.progress!==a.progress){
    g.userData.progress=a.progress
    mesh.geometry.setDrawRange(0,3*Math.floor(mesh.geometry.index.count*max(.075,a.progress)/3))
   }
  }
  if(settlement.nodesChanged){
   settlement.nodesChanged=false
   const ids=new Set(settlement.nodes.map(a=>a.id))
   for(const [id,g] of piles)if(!ids.has(id)){discard(g);piles.delete(id)}
   for(const a of settlement.nodes){
    const old=piles.get(a.id)
    if(old&&old.position.x===a.x&&old.position.z===a.z)continue
    if(old)discard(old)
    piles.set(a.id,create(a))
   }
  }
  for(const [id,g] of piles){
   g.visible=range(g.position,p)<14
   const targeted=settlement.target?.id===id
   g.children[0].material=targeted?preview:shader
   if(targeted&&!ghost)preview.uniforms.ghost.value=.58
  }
 }
 function carry(a,jaw){
  if(!jaw)return
  let mesh=cargo.get(a)
  if(mesh)mesh.visible=a.haul!=null
  if(a.haul==null)return
  if(!mesh){
   mesh=new T.Mesh(geometry(a.haul),shader)
   mesh.position.set(1.15,.59,0)
   jaw.add(mesh);cargo.set(a,mesh)
  }
  mesh.geometry=geometry(a.haul)
  mesh.scale.setScalar(a.haul===0?.81:1)
  mesh.rotation.y=a.haul===1?1.57:0
 }
 return {show,update,carry}
}
