import * as T from './three.module.min.js'
import {bankDistance,water} from './world.js'

// In paw coordinates +X points forward. All dimensions are in metres.
// The rim catches light while the indented pad and toes stay in shade.
const fragment=`
varying vec3 worldPos,meta,mark,cut;
varying vec2 tex;
uniform float snowpack;
uniform vec3 sunlight;
uniform sampler2D velvet;
float oval(vec2 p,float x,float z,float a,float b){
 return (length((p-vec2(x,z))/vec2(a,b))-1.)*min(a,b);
}
float imprint(vec2 p,float kind){
 p.y=abs(p.y);
 if(kind<1.5){
  // Wider forepaw and longer heel on the hind paw, five toes and claw tips.
  float d=kind<.5?oval(p,-.028,0.,.068,.099):oval(p,-.049,0.,.095,.079);
  d=min(d,oval(p,.003,0.,.046,.089));
  for(int j=0;j<3;j++){
   float i=float(j),x=.102-.009*i*i;
   d=min(d,oval(p,x,.042*i,.035,.0175));
   d=min(d,oval(p,x+.054,.042*i,.013,.005));
  }
  return d;
 }
 if(kind<2.5){
  float pad=oval(p,-.028,.013,.034,.028);
  return min(pad,min(oval(p,.038,.015,.025,.013),oval(p,.014,.042,.022,.011)));
 }
 if(kind<3.5){
  // Paired cloven hoof, narrowing toward the toe.
  return oval(p,0.,.026-.16*p.x,.069,.018);
 }
 return kind<4.5?oval(p,0.,0.,.04,.028):oval(p,0.,0.,.078,.033);
}
void main(){
 float margin=snowpack-tex.y;
 float alpha=mark.y*smoothstep(-.01,.115,margin)*(1.-cut.x);
 if(alpha<.005)discard;
 vec2 p=meta.yz;
 float d=imprint(p,mark.x);
 float edge=clamp(.004+.5*length(fwidth(p)),.005,.024);
 float grain=texture2D(velvet,worldPos.xz*3.1).g-.28;
 float c=cos(mark.z),s=sin(mark.z);
 vec2 light=mat2(c,s,-s,c)*sunlight.xz;
 float slope=clamp((imprint(p+.013*light,mark.x)-d)/.013,-1.,1.);
 d+=.018*grain+.013*(1.-mark.y);
 float core=1.-smoothstep(-edge,edge+.004,d);
 float rim=1.-smoothstep(0.,edge+.016,abs(d-.007));
 float wall=1.-smoothstep(.0,.034,abs(d+.011));
 vec3 shade=vec3(.29,.375,.49)-wall*(.05+.19*slope)+.14*grain;
 vec3 colour=mix(vec3(.94,.965,1.),shade,core);
 float glint=rim*(.15+.18*slope);
 gl_FragColor=vec4(colour,alpha*(.68*core+max(0.,glint)*(1.-core)));
}`

// Two bounded batches keep distant wildlife from evicting the player's trail.
// Use the exact same triangle split and vertex displacement as the terrain.
export function snowTracks(scene,world,uniforms,vertex){
 const freshSnow={value:0}
 const material=new T.ShaderMaterial({vertexShader:vertex,fragmentShader:fragment,
  defines:{TRACKS:1},uniforms:{...uniforms,freshSnow},transparent:true,depthWrite:false,
  polygonOffset:true,polygonOffsetFactor:-1,polygonOffsetUnits:-2})
 const {step}=world
 function batch(count){
  const geo=new T.BufferGeometry(),indices=[]
  function attr(name,n){
   const buffer=new T.BufferAttribute(new Float32Array(count*25*n),n).setUsage(T.DynamicDrawUsage)
   geo.setAttribute(name,buffer)
   return buffer
  }
  const pos=attr('position',3),uv=attr('uv',2),info=attr('info',3),print=attr('print',4)
  for(let i=0;i<count*25;i++)if(i%5<4&&i%25<20)indices.push(i,i+5,i+1,i+1,i+5,i+6)
  geo.setIndex(indices);geo.setDrawRange(0,0)
  const mesh=new T.Mesh(geo,material)
  mesh.frustumCulled=false;mesh.visible=false
  scene.add(mesh)
  let next=0,end=0
  function clear(){
   mesh.visible=false;next=end=0;geo.setDrawRange(0,0)
  }
  function put(x,z,yaw,kind,size){
   const c=Math.cos(yaw)/size,s=Math.sin(yaw)/size
   const x0=Math.round(x/step)*step,z0=Math.round(z/step)*step
   const first=next*25,life=(kind<2?26:kind<4?18:13)*Math.sqrt(size)
   for(let j=0;j<25;j++){
    const u=x0+(j%5-2)*step,v=z0+(Math.floor(j/5)-2)*step,k=first+j
    pos.setXYZ(k,u,world.ground(u,v),v)
    uv.setXY(k,bankDistance(u,v),world.snowLine(u,v))
    info.setXYZ(k,2,(u-x)*c-(v-z)*s,(u-x)*s+(v-z)*c)
    print.setXYZW(k,kind,freshSnow.value,life,yaw)
   }
   for(const a of [pos,uv,info,print]){
    a.addUpdateRange(first*a.itemSize,25*a.itemSize)
    a.needsUpdate=true
   }
   geo.setDrawRange(0,Math.max(geo.drawRange.count,(next+1)*96))
   next=(next+1)%count;mesh.visible=true
   end=Math.max(end,freshSnow.value+life)
  }
  return {put,clear,expire(){if(mesh.visible&&freshSnow.value>=end)clear()}}
 }
 const player=batch(320),others=batch(1280)
 let pack=0
 function advance(dt){
  const level=uniforms.snowpack.value
  if(level<.06){
   if(pack>=.06){player.clear();others.clear();freshSnow.value=0}
  }else{
   // Integrate precipitation, including pauses and changes in storm intensity.
   // Retreating snow erases depressions as the surface melts.
   freshSnow.value+=dt*uniforms.frost.value.x+Math.max(0,pack-level)*26
   player.expire();others.expire()
  }
  pack=level
 }
 function stamp(x,z,yaw,kind,size,own=false){
  if(pack<.06||pack-world.snowLine(x,z)<.012)return
  const y=world.ground(x,z)
  if(y<water+.03&&bankDistance(x,z)<.58||world.ice(x,z)>.01)return
  const h=world.footing(x,z)
  if(h-y<.0004||Math.abs(world.support(x,z)-h)>.045)return
  const target=own?player:others
  target.put(x,z,yaw,kind,size)
 }
 // Ungulates, hares and wolves animate their limbs on a phase cycle.
 // Test the crossing rather than one frame so fast movement also leaves tracks.
 function stride(kind,before,after,x,z,yaw,legs){
  if(pack<.06||before>=after)return
  const c=Math.cos(yaw),s=Math.sin(yaw)
  for(const leg of legs){
   const side=leg.s,front=kind===2?leg.f>0:leg.front
   const contact=kind===2?(side*leg.f>0?.5:0):kind===3?
    (front?.5:1)-side*.63/(2*Math.PI):(front?.55:.78)-side*.26/(2*Math.PI)
   if(Math.floor(before-contact)===Math.floor(after-contact))continue
   const local=leg.limb.position
   const u=local.x+(kind===3?.045:kind===2?.041:.029),v=local.z
   stamp(x+c*u+s*v,z-s*u+c*v,yaw,kind===4&&!front?5:kind,1)
  }
 }
 return {advance,stamp,stride}
}
