import * as T from './three.module.min.js'
import {water,waterGLSL,bankDistance} from './world.js'
const V=(...x)=>new T.Vector3(...x), {sin,cos,abs,min,max,sqrt,exp,PI,pow,atan2}=Math, TAU=2*PI
const sat=x=>min(1,max(0,x)), mix=(a,b,t)=>a+(b-a)*t, smooth=(a,b,x)=>{let u=sat((x-a)/(b-a));return u*u*(3-2*u)}
const sq=x=>x*x, gauss=(x,y,z=0)=>exp(-x*x-y*y-z*z)
let seed=27182
function rand(){seed=(Math.imul(seed,1664525)+1013904223)>>>0;return seed/4294967296}
const signed=()=>rand()*2-1
// Value noise in bind space. Neighbouring fibres share a direction and a pigment.
const grid=Float32Array.from({length:64**3},signed)
function noise(x,y,z,f){
 x*=f;y*=f;z*=f
 let i=Math.floor(x),j=Math.floor(y),k=Math.floor(z),a=smooth(0,1,x-i),b=smooth(0,1,y-j),c=smooth(0,1,z-k)
 let row=(y,z)=>{let h=((y&63)<<6)+((z&63)<<12);return mix(grid[h+(i&63)],grid[h+((i+1)&63)],a)}
 return mix(mix(row(j,k),row(j+1,k),b),mix(row(j,k+1),row(j+1,k+1),b),c)
}
const bones=Array.from({length:18},()=>new T.Matrix4())
export const sunWorld=V(1,.22,.68).normalize()
const sunDir=sunWorld.clone()
export const canopyMap={grove:{value:null},groveVP:{value:new T.Matrix4()}}
const joints={...canopyMap,tone:{value:1},wetAtlas:{value:null},hasWet:{value:false},skinOffset:{value:0},localEye:{value:V()},canopy:{value:1},pose:{value:bones},time:{value:0},pelt:{value:null},
 lightVP:{value:new T.Matrix4()},shadowDepth:{value:null},sunDir:{value:sunDir}}
export const coatTexture=joints.pelt
const vertex=`
uniform mat4 pose[18], lightVP, groveVP;
uniform sampler2D wetAtlas;
uniform int skinOffset;
uniform bool hasWet;
float dampness(int index,int knot){
 if(!hasWet)return 0.;
 return texelFetch(wetAtlas,ivec2(index%1024,index/1024),0)[knot];
}
uniform sampler2D grove;
uniform float time,tone;
uniform vec3 sunDir,localEye;uniform float canopy;
uniform sampler2D shadowDepth,pelt;
attribute vec3 joint,pigment,groom;
varying vec3 shade;
#ifdef FIBRE
 attribute vec3 root,axis,bend,hairNormal,frizz;
 attribute float thickness;
#else
 varying vec2 coatUV;
#endif
// Compare distances in light space, softening the silhouette through the fur.
float transmission(vec3 p){
 vec3 q=(lightVP*vec4(p,1.)).xyz*.5+.5;
 float depth=texture2D(shadowDepth,q.xy).x;
 return 1.-smoothstep(.0008,.013,q.z-depth);
}
void main(){
 mat4 skin=pose[int(joint.x)]*(1.-joint.z)+pose[int(joint.y)]*joint.z;
 vec3 L=sunDir;
 #ifdef FIBRE
 float u=position.y;
 float wet=dampness(gl_InstanceID,int(floor(3.*u+.45)));
 vec3 n=normalize(mat3(skin)*hairNormal);
 vec3 d=mat3(skin)*axis;
 vec3 curv=mat3(skin)*bend;
 vec3 k=mat3(skin)*frizz;
 float len=length(d);
 // Damp fibres lie down against the undercoat and gather into locks.
 float lock=.5+.5*sin(129.*root.z+56.*root.x+17.*sin(4.*root.y));
 d-=wet*(n*max(0.,dot(n,d))*.61+vec3(0.,len*(.14+.16*lock),0.));
 k*=1.-.84*wet;curv*=1.-.61*wet;
 // Lag the soft ends behind the shoulder motion, leaving roots fixed.
 float wave=sin(root.x*8.-time*7.757+.9*root.y)+.5*sin(3.88*time+root.z*6.);
 vec3 flutter=vec3(-.031,.057,.044)*len*wave*smoothstep(.02,.13,len);
 vec3 p=(skin*vec4(root,1.)).xyz+u*d+u*(u-1.)*curv+u*u*flutter*(1.-wet)+position.z*k;
 vec3 v=normalize(localEye-p);
 vec3 t=normalize(d+(2.*u-1.)*curv+2.*u*flutter+(1.-6.*u*(1.-u))*k*5.);
 p+=normalize(cross(v,t))*position.x*thickness;
 #else
 float wet=dampness(skinOffset+gl_VertexID,0);
 vec3 n=normalize(mat3(skin)*normal);
 vec3 p=(skin*vec4(position,1.)).xyz+n*groom.z*.15;
 vec3 v=normalize(localEye-p);
 coatUV=groom.xy;
 #endif
 float direct=transmission(p);
 float lambert=max(0.,dot(n,L)*.78+.22);
 float facing=clamp(dot(n,v),0.,1.);
 vec3 sun=vec3(1.,.775,.51);
 vec3 sky=mix(vec3(.39,.355,.34),vec3(.86,.95,1.08),.5+.5*n.y);
 sky+=vec3(.15,.16,.17)*max(0.,dot(n,normalize(vec3(.84,.24,.63))));
 // Project the same canopy shadows onto the guard hairs and undercoat.
 vec3 canopyCoord=(groveVP*modelMatrix*vec4(p,1.)).xyz*.5+.5;
 float blocked=smoothstep(.00045,.0019,canopyCoord.z-texture2D(grove,canopyCoord.xy).x);
 direct*=mix(1.,.34,blocked)*(.78+.27*canopy);
 vec3 illumination=sky+sun*lambert*direct*1.04;
 #ifdef FIBRE
 // Interpolate colour from dark medulla to weathered tips. Sample at the
 // follicle, not in screen space, so markings stay anchored through the gait.
 float patchTone=textureLod(pelt,groom.xy,4.).g;
 float patchTint=clamp(.65+1.32*patchTone,.68,1.4);
 vec3 dye=pigment*mix(vec3(.68,.56,.52),vec3(1.09,1.13,1.19),u*u);
 vec3 c=dye*illumination*(.53+.53*u)*patchTint;
 vec3 H=normalize(L+v);
 float tangentDot=dot(t,H);
 float glint=pow(max(0.,1.-(tangentDot-.10)*(tangentDot-.10)),28.);
 float fuzz=pow(max(0.,1.-(tangentDot+.21)*(tangentDot+.21)),8.);
 float rim=pow(1.-facing,3.8);
 c+=sun*direct*(glint*.18+fuzz*.074)*(.1+lambert)*u;
 c+=sun*(.14+.86*direct)*rim*(.042+1.14*lambert)*u*(.32+pigment.r);
 #else
 vec3 c=pigment*illumination;
 #endif
 c*=mix(vec3(1.),vec3(.39,.405,.445),wet);
 #ifdef FIBRE
 float shine=pow(max(0.,1.-tangentDot*tangentDot),103.);
 c+=wet*u*(.48+.52*lock)*(shine*(.066+.42*direct)*sun+vec3(.053,.081,.094)*rim);
 #endif
 shade=c*tone*(.74+.26*smoothstep(-.02,.52,p.y));
 gl_Position=projectionMatrix*modelViewMatrix*vec4(p,1.);
}`
const fragment=`varying vec3 shade;
#ifndef FIBRE
 uniform sampler2D pelt;
 varying vec2 coatUV;
#endif
void main(){
 vec3 c=shade;
 #ifndef FIBRE
 vec3 detail=texture2D(pelt,coatUV,-.45).rgb;
 c*=clamp(vec3(.18)+detail*vec3(1.42,1.94,2.38),vec3(.23),vec3(1.5));
 #endif
 gl_FragColor=vec4(c,1.);
}`
// A second, light-facing render of the animated undercoat creates shadows
// between locks, under the neck, on the far legs and on the forest floor.
function lightPass(geometry){
 const size=mobile?768:1536
 const depth=new T.DepthTexture(size,size,T.UnsignedIntType)
 const target=new T.WebGLRenderTarget(size,size,{depthTexture:depth})
 const camera=new T.OrthographicCamera(-1.68,1.68,1.68,-1.68,.1,6)
 const center=V(0,.71,0)
 camera.position.copy(center).addScaledVector(sunDir,3)
 camera.lookAt(center);camera.updateMatrixWorld()
 joints.lightVP.value.multiplyMatrices(camera.projectionMatrix,camera.matrixWorldInverse)
 joints.shadowDepth.value=depth
 const caster=new T.Mesh(geometry,new T.ShaderMaterial({
  uniforms:{pose:joints.pose,pelt:joints.pelt},side:T.DoubleSide,
  vertexShader:`uniform mat4 pose[18];uniform sampler2D pelt;
   attribute vec3 joint,groom;
   void main(){
    mat4 skin=pose[int(joint.x)]*(1.-joint.z)+pose[int(joint.y)]*joint.z;
    float height=groom.z*(.16+.75*textureLod(pelt,groom.xy,4.).g);
    gl_Position=projectionMatrix*viewMatrix*skin*vec4(position+normal*height,1.);
   }`,
  fragmentShader:`void main(){gl_FragColor=vec4(1.);}`
 }))
 caster.frustumCulled=false
 const pass=new T.Scene();pass.add(caster)
 return (renderer,eye,yaw,canopy,tilt=0)=>{
  joints.localEye.value.copy(eye)
  joints.canopy.value=canopy
  sunDir.copy(sunWorld).applyAxisAngle(upY,-yaw).applyAxisAngle(V(0,0,1),-tilt)
  camera.position.copy(center).addScaledVector(sunDir,3)
  camera.lookAt(center);camera.updateMatrixWorld()
  joints.lightVP.value.multiplyMatrices(camera.projectionMatrix,camera.matrixWorldInverse)
  renderer.setRenderTarget(target);renderer.render(pass,camera);renderer.setRenderTarget(null)
 }
}
export const shadowUniforms={lightVP:joints.lightVP,shadowDepth:joints.shadowDepth}
function surfaceMaterial(fibre){
 return new T.ShaderMaterial({uniforms:joints,defines:fibre?{FIBRE:1}:{},vertexShader:vertex,fragmentShader:fragment,side:T.DoubleSide})
}
const bodyData={position:[],normal:[],joint:[],pigment:[],groom:[]}, elements=[]
const furData={root:[],groom:[],frizz:[],hairNormal:[],axis:[],bend:[],joint:[],pigment:[],thickness:[]}
const mobile=globalThis.matchMedia?.('(pointer:coarse)').matches??false
const density=mobile?15800:31800
const simple=j=>()=>[j,j,0]
const torsoJoint=p=>p.x<.46?[0,1,smooth(-.62,.46,p.x)]:[1,2,smooth(.46,.86,p.x)]
// The surface is lofted through anatomical sections, with sculpted brows and eye sockets.
function loft(rows,vertical,skin,type,detail=4,steps=56,offset=0,sculpt=null){
 const loops=[]
 for(let a=0;a<=(rows.length-1)*detail;a++){
  const i=min(rows.length-2,Math.floor(a/detail)),t=a/detail-i
  let [u,m,r,w]=rows[i].map((v,h)=>{let l=rows[max(0,i-1)][h],b=rows[i+1][h],q=rows[min(rows.length-1,i+2)][h]
   return v+.5*t*(b-l+t*(2*l-5*v+4*b-q+t*(3*v-l-3*b+q)))})
  let loop=[]
  for(let k=0;k<steps;k++){
   let f=k*TAU/steps, s=cos(f)*max(.0001,r),z=offset+sin(f)*max(.0001,w)
   let p=vertical?V(m+s,u,z):V(u,m+s,z)
   if(sculpt)sculpt(p,f,a)
   loop.push(p)
  }
  loops.push(loop)
 }
 let base=bodyData.position.length/3, ns=[]
 for(let i=0;i<loops.length;i++){
  const nl=[]
  for(let j=0;j<steps;j++){
   const loop=loops[i],p=loop[j],axis=loops[min(i+1,loops.length-1)][j].clone().sub(loops[max(0,i-1)][j])
   let n=loop[(j+1)%steps].clone().sub(loop[(j+steps-1)%steps]).cross(axis).normalize()
   nl.push(n)
   bodyData.position.push(...p.toArray());bodyData.normal.push(...n.toArray());bodyData.joint.push(...skin(p));bodyData.pigment.push(...coat(p,n,type,false,null,j*TAU/steps))
  }
  ns.push(nl)
 }
 for(let i=1;i<loops.length;i++)for(let j=0;j<steps;j++){
  const k=(j+1)%steps, a=base+(i-1)*steps+j,b=base+(i-1)*steps+k
  elements.push(a,b,a+steps,b,b+steps,a+steps)
  const p=loops[i-1][j],q=loops[i-1][k],r=loops[i][j],s=loops[i][k]
  const area=q.clone().sub(r).cross(s.clone().sub(p)).length()*.5
  const factor=type==='ear'?4:type==='toe'?1.7:type==='jaw'?4:type==='body'&&p.x>.78?4.6:1
  let count=Math.floor(area*density*factor+rand())
  for(let h=0;h<count;h++){
   let f=rand(),g=rand(),pt=p.clone().lerp(q,f).lerp(r.clone().lerp(s,f),g)
   let n=ns[i-1][j].clone().lerp(ns[i-1][k],f).lerp(ns[i][j].clone().lerp(ns[i][k],f),g).normalize()
   coat(pt,n,type,true,skin,(j+f)*TAU/steps)
  }
 }
}
// Bind each lock to a scattered guide on a 3D lattice. This follows the
// surface around a turning shoulder without a seam between front and side.
function lock(p,n,length){
 const cell=length*.52
 let x=p.x/cell,y=p.y/cell,z=p.z/cell
 let ix=Math.floor(x),iy=Math.floor(y),iz=Math.floor(z),best=10,bx,by,bz,seed
 for(let i=ix;i<=ix+1;i++)for(let j=iy;j<=iy+1;j++)for(let k=iz;k<=iz+1;k++){
  const h=((i&63)+((j&63)<<6)+((k&63)<<12))
  let a=i-x+.32*grid[h],b=j-y+.32*grid[h^33111],c=k-z+.32*grid[h^124788]
  let r=a*a+b*b+c*c
  if(r<best){best=r;bx=a;by=b;bz=c;seed=h}
 }
 let pull=V(bx,by,bz)
 pull.addScaledVector(n,-pull.dot(n))
 return {pull,bias:grid[seed^82591],curl:grid[seed^901],tone:grid[seed^7021]}
}
function coat(p,n,type,hair,skin,f){
 const {x,y,z}=p,Z=abs(z)
 let wave=noise(x,y,z,6), patch=noise(x,y,z,17),clump=noise(x,y,z,43),tip=noise(x,y,z,93)
 let len=.115,dx=-.72,dy=-.9,dz=z*.15,light=1,tan=0,fluff=.51
 const eye=gauss((x-1.024)/.064,(y-.875)/.047,(Z-.129)/.057)
 // The two flanks meet along the spine. UVs follow the cross section, so
 // the fine underfur wraps over the top of the shoulders.
 let arc=Math.acos(cos(f))
 let u=x,v=y
 if(type==='body'){
  const head=smooth(.65,1.005,x),snout=smooth(.977,1.139,x),belly=smooth(.84,.43,y)
  const mane=gauss((x-.39)/.27,(y-1.04)/.41)
  const cheek=gauss((x-.854)/.116,(y-.819)/.11)
  const ridge=smooth(.89,1.37,y)
  const bib=gauss((x-.646)/.14,(y-.806)/.19)
  dx=-.46-.56*ridge-.47*head+.38*mane+.48*bib
  dy=-1.06+.54*head+.39*snout+.41*ridge
  dz=z*(.26+ridge*.78)
  len=mix(.106+.058*mane+.02*belly+.032*bib,.028,head)+.019*cheek
  len*=(1-.71*snout)*(1-.84*eye)
  tan=.31*head+.72*snout-.21*cheek
  light=(.933+.097*ridge+.14*head-.31*belly+.098*snout)*(1-.76*eye)
  light*=1-.37*gauss((x-.833)/.083,(y-1.057)/.11,(Z-.176)/.08)
  light*=1-.41*smooth(1.172,1.219,x)
  light*=1-.38*gauss((x-1.13)/.13,(y-.66)/.026)
  light*=1+.12*gauss((x-.24)/.28,(y-1.125)/.18)-.2*bib
  dy+=.84*gauss((x-1.015)/.11,(y-.944)/.06)
  fluff+=.11*mane-.23*head-.09*belly
  let lateral=(1.571-arc)*.315
  u=(x-.52*lateral+.025*wave)*1.78
  v=(lateral+.34*x+.018*patch)*1.66
  // The short hairs of the muzzle sweep out from the nose.
  u+=head*(-.85*lateral+.92*(x-.87))
  v+=head*(2.71*(x-.87)-1.12*lateral)
 }else if(type==='ear'){
  len=.024;dx=-.36;dy=.85;dz=z*1.6;fluff=.63;tan=.48
  light=.49+.84*smooth(1.065,1.18,y)
  if(n.x>.3)light*=.21+.79*smooth(.031,.067,Math.hypot(y-1.105,Z-.19))
  u=(x+z)*3;v=-y*4
 }else if(type==='jaw'){
  len=.016;light=.74;tan=.68;dx=-1;dy=-.36
  u=arc*.34;v=x*3
 }else{
  let top=smooth(.07,.87,y)
  let shoulder=gauss((x-.335)/.22,(y-.83)/.25)
  let haunch=gauss((x+.73)/.21,(y-.69)/.26)
  len=type==='toe'?.011:.031+.072*top+.038*shoulder+.016*haunch
  dx=-.05-.35*top+.76*smooth(.17,.04,y)-.17*haunch;dy=-1
  light=(.65+.28*top)*(.56+.44*smooth(.04,.22,Z))
  light*=1-.31*gauss((y-.6)/.33,Z/.15)
  if(type==='toe')light=.46
  light*=1-.38*smooth(.09,.01,y)
  u=.37*arc+.13*y+.025*wave+Math.sign(x)*.25
  v=1.93*y+.043*wave
 }
 if(!hair){
  bodyData.groom.push(u,v,len)
  let k=light*(1+.085*wave+.069*patch)
  return [k*(.54+.225*tan),k*(.335+.223*tan),k*(.217+.197*tan)]
 }
 if((type==='leg'||type==='toe')&&y<.023&&n.y<-.3)return
 // Dense short wool, longer grouped locks, then sparse pale guard hairs.
 const guide=lock(p,n,len)
 const choice=rand(),guard=choice>.881,wool=choice<.29
 const contrast=smooth(.009,.065,len)
 const bundle=mix(.25,1,contrast)
 let variation=.14*wave+.13*patch+.105*clump+.085*tip+bundle*.187*guide.tone
 light*=max(.38,1+variation)*(.99+.27*signed()+.105*signed())
 if(guard){light*=1.24;tan+=.23}
 if(wool)light*=.83
 let color=[light*(.60+.184*tan),light*(.369+.224*tan),light*(.23+.192*tan)]
 furData.groom.push(u,v,len)
 len*=max(.46,1+.12*wave+.142*patch+.09*clump+.18*guide.bias+.15*signed())*(guard?1.32:wool?.56:1)
 const tangent=V(dx+.3*patch+.12*tip,dy+.25*wave+.13*clump,dz+.34*noise(x+4,y,z,24)+.11*tip)
 tangent.addScaledVector(n,-tangent.dot(n)).normalize()
 const side=tangent.clone().cross(n).normalize()
 const jitter=wool?.16:guard?.12:.052
 const d=tangent.clone().multiplyScalar(.86).addScaledVector(n,fluff+.109*clump+.109*guide.bias+jitter*signed())
 d.addScaledVector(guide.pull,wool?.13:guard?.21:.414)
 d.addScaledVector(side,.138*guide.curl+jitter*signed())
 d.y-=.118
 const curve=side.clone().multiplyScalar(.41*guide.curl+.23*patch+.22*signed()).addScaledVector(n,-.86-.21*signed())
 curve.y-=.105
 const kink=side.multiplyScalar(.037*guide.bias+.028*signed()).addScaledVector(n,.03*tip+.028*signed())
 furData.root.push(...p.toArray());furData.hairNormal.push(...n.toArray());furData.joint.push(...skin(p))
 furData.axis.push(...d.multiplyScalar(len).toArray());furData.bend.push(...curve.multiplyScalar(len).toArray())
 furData.frizz.push(...kink.multiplyScalar(len).toArray())
 furData.pigment.push(...color)
 const width=guard?.00051:wool?.00114:.00086
 furData.thickness.push((mobile?1.43:1)*width*(1+.32*signed())*mix(.56,1,contrast))
}
function torso(){
 loft([
 [-1.025,.84,.001,.001],[-1.01,.84,.144,.123],[-.96,.862,.244,.203],[-.88,.89,.316,.257],[-.755,.927,.367,.302],
 [-.59,.938,.395,.326],[-.39,.924,.401,.335],[-.18,.918,.394,.337],[.04,.924,.397,.326],[.205,.958,.398,.303],
 [.346,1.004,.411,.30],[.464,1.018,.39,.286],[.585,1.021,.319,.263],[.72,.987,.271,.235],[.81,.938,.242,.226],
 [.885,.931,.225,.214],[.939,.905,.197,.193],[.995,.868,.174,.155],[1.028,.845,.15,.134],
 [1.052,.83,.132,.122],[1.071,.81,.11,.11],[1.104,.783,.098,.101],[1.15,.753,.086,.093],[1.19,.736,.069,.081],[1.212,.73,.052,.066],[1.228,.731,.005,.006]
 ],false,torsoJoint,'body',5,96,0,(p,f)=>{
  let {x,y,z}=p,Z=abs(z),side=Math.sign(z)
  let orbit=gauss((x-1.026)/.033,(y-.874)/.025,(Z-.13)/.05),brow=gauss((x-1.016)/.048,(y-.915)/.021,(Z-.117)/.065)
  p.z+=side*(-.017*orbit+.021*brow+.018*gauss((x-.94)/.079,(y-.801)/.069))
  p.y+=.011*brow-.007*gauss((x-1.071)/.031,(y-.923)/.033)
  p.z+=side*.017*gauss((x-1.151)/.062,(y-.716)/.04)
  if(x>.99)p.y+=.011*gauss((x-1.15)/.087,(y-.66)/.028)
  if(x<.8){
   let q=.017*noise(x,y,z,6)+.006*noise(x,y,z,14)
   p.y+=q*cos(f);p.z+=q*sin(f)
  }
 })
 loft([[.895,.75,.004,.004],[.96,.726,.061,.112],[1.015,.707,.063,.105],[1.085,.675,.046,.09],[1.144,.659,.027,.077],[1.177,.663,.022,.05],[1.19,.664,.002,.003]],false,simple(17),'jaw',4,40)
 for(let s of [-1,1]){
  loft([[1.165,.806,.0002,.0002],[1.153,.807,.028,.039],[1.132,.809,.043,.058],[1.097,.814,.05,.069],[1.058,.82,.05,.067],[1.018,.811,.032,.05],[1.,.809,.001,.001]],true,simple(s<0?15:16),'ear',4,48,s*.174,(p,f)=>{
    let a=abs(p.z)-.174;p.x-=a*.5+.034*smooth(.1,.8,cos(f))*gauss(a/.047,(p.y-1.097)/.048);p.z+=s*(.017+(p.y-1.09)*.29);p.y+=.029;p.x+=.021
  })
 }
}

const legs=[], props=new T.Group(),headParts=new T.Group(),mandible=new T.Group(),eyes=[]
function solid(parent,center,size,material,modifier){
 const geo=new T.SphereGeometry(1,modifier&&center[0]>1.2?112:36,modifier&&center[0]>1.2?80:24)
 const points=geo.attributes.position
 if(modifier){
  for(let i=0;i<points.count;i++){
   let p=V().fromBufferAttribute(points,i);modifier(p);points.setXYZ(i,p.x,p.y,p.z)
  }
  geo.computeVertexNormals()
 }
 const o=new T.Mesh(geo,material)
 o.position.set(...center);o.scale.set(...size);parent.add(o);return o
}
const mat=(color,roughness=.54)=>new T.MeshStandardMaterial({color,roughness})
function line(parent,points,width,m){
 let geo=new T.TubeGeometry(new T.CatmullRomCurve3(points.map(p=>V(...p))),16,width,6,false)
 parent.add(new T.Mesh(geo,m))
}
function face(){
 props.add(headParts,mandible);headParts.matrixAutoUpdate=mandible.matrixAutoUpdate=false
 solid(mandible,[1.077,.703,0],[.114,.022,.079],mat(0x592c2b,.51)).rotation.z=-.29
 solid(headParts,[1.113,.702,0],[.082,.021,.063],mat(0x271417,.64)).rotation.z=-.2
 let skin=mat(0x281918), black=mat(0x090608,.37), nose=mat(0x241d1c,.36), eye=mat(0x100807,.14),gleam=new T.MeshBasicMaterial({color:0xfff4db})
 // A textured rhinarium with a recessed central groove and paired nares.
 const grain=new Uint8Array(256*192*4)
 for(let i=0;i<256;i++)for(let j=0;j<192;j++){
  const x=i/5,y=j/5
  let d1=9,d2=9
  for(let a=Math.floor(x)-1;a<=Math.floor(x)+1;a++)for(let b=Math.floor(y)-1;b<=Math.floor(y)+1;b++){
   let hash=(a&63)+(b&63)*64
   const d=sq(x-a-.45-.32*grid[hash])+sq(y-b-.45-.32*grid[hash+17099])
   if(d<d1){d2=d1;d1=d}else d2=min(d,d2)
  }
  const b=Math.floor(53+142*smooth(.0,.31,d2-d1)+24*signed())
  grain.set([b,b,b,255],(j*256+i)*4)
 }
 const tex=new T.DataTexture(grain,256,192)
 tex.magFilter=T.LinearFilter;tex.minFilter=T.LinearMipmapLinearFilter;tex.generateMipmaps=true;tex.needsUpdate=true
 nose.bumpMap=tex;nose.bumpScale=.00021;nose.roughnessMap=tex;nose.roughness=.69
 solid(headParts,[1.212,.741,0],[.043,.043,.081],nose,p=>{
  p.z=Math.sign(p.z)*pow(abs(p.z),.82)*(1+.19*p.y)
  p.x=Math.sign(p.x)*pow(abs(p.x),.74)+.18*p.y
  p.y=Math.sign(p.y)*pow(abs(p.y),.85)-.187*p.z*p.z
  const side=Math.abs(p.z)
  if(p.x>0){
   const opening=gauss((side-.506)/.275,(p.y+.181-.23*(side-.5))/.27)
   const cleft=gauss(p.z/.055,(p.y+.47)/.49)
   p.x-=.61*opening+.102*cleft
   p.y+=.043*gauss((side-.74)/.21,(p.y-.038)/.23)
  }
 })
 line(headParts,[[1.25,.737,0],[1.241,.711,0],[1.221,.688,0],[1.199,.675,0]],.00155,black)
 for(let s of [-1,1]){
  const nostril=solid(headParts,[1.235,.734,s*.041],[.008,.012,.019],mat(0x040304,.97))
  nostril.rotation.x=-s*.32;nostril.rotation.y=-s*.45
  line(headParts,[[1.246,.731,.024*s],[1.247,.745,.037*s],[1.239,.746,.058*s],[1.224,.735,.073*s]],.0033,nose)
  const socket=new T.Group()
  socket.position.set(1.026,.874,.123*s);socket.rotation.y=s*.66
  headParts.add(socket);eyes.push(socket)
  solid(socket,[0,0,0],[.026,.018,.014],skin)
  solid(socket,[0,0,s*.005],[.020,.014,.014],eye)
  const iris=new T.ShaderMaterial({
   vertexShader:`varying vec3 irisPoint,viewDir,worldNormal;
    void main(){
     irisPoint=position;
     viewDir=cameraPosition-(modelMatrix*vec4(position,1.)).xyz;
     worldNormal=mat3(modelMatrix)*vec3(position.xy*.46,position.z);
     gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.);
    }`,
   fragmentShader:`varying vec3 irisPoint,viewDir,worldNormal;
    void main(){
     vec2 st=irisPoint.xy;
     float a=atan(st.y,st.x);
     float striae=.82+.1*sin(a*53.)+.11*sin(a*116.+sin(19.*a)*3.);
     float r=length(st);
     vec3 col=vec3(.46,.228,.076)*striae*(.78-.41*st.y);
     col*=1.-smoothstep(.72,.99,r)*.79;
     col=mix(vec3(.029,.019,.016),col,smoothstep(.57,.631,r));
     vec3 reflection=reflect(-normalize(viewDir),normalize(worldNormal));
     float sky=smoothstep(.24,.81,reflection.y);
     col+=vec3(.24,.29,.315)*sky*(.67+.26*sin(reflection.x*16.));
     col+=vec3(.71,.64,.56)*pow(max(0.,dot(reflection,normalize(vec3(.72,.76,.36)))),100.);
     gl_FragColor=vec4(col,1.);
    }`
  })
  solid(socket,[.001,.0006,.016*s],[.0114,.0107,.0049],iris)
  solid(socket,[.004,.0047,.0207*s],[.0014,.00115,.0005],gleam)
  for(let k of [-1,1])line(socket,[[-.024,.003,.007*s],[-.011,k*.010+.002,.014*s],[.004,k*.012,.016*s],[.016,k*.008-.001,.012*s],[.024,-.004,.005*s]],k>0?.0032:.0021,skin)
  line(headParts,[[1.038,.688,s*.084],[1.06,.689,s*.094],[1.09,.681,s*.093],[1.14,.673,s*.084],[1.174,.668,s*.059],[1.193,.666,s*.029],[1.198,.671,0]],.0032,skin)
  const whisker=mat(0x977762)
  for(let j=0;j<20;j++){
   let x=1.09+.089*rand(),y=.69+rand()*.041,z=s*(.098-(x-1.11)*.19)
   line(headParts,[[x,y,z],[x-.014,y+.001,z+s*.014],[x-.033*rand()-.015,y-.026*rand(),z+s*(.025+rand()*.019)]],.000217,whisker)
  }
 }
}
function leg(front,s){
 const id=3+legs.length*3,x=front?.447:-.656,z=s*(front?.198:.194),knee=front?.49:.47
 const upper=front?-.127:.117,ankle=front?0:-.042
 const hip=V(x,.908,z),elbow=V(x+upper,knee,z),heel=V(x+ankle,.119,z)
 const weights=p=>p.y>.69?[front?1:0,id,smooth(1.139,.72,p.y)]:p.y>.284?[id,id+1,smooth(knee+.174,knee-.154,p.y)]:[id+1,id+2,smooth(.202,.068,p.y)]
 let shape=front?[
 [1.207,-.047,.001,.001],[1.147,-.046,.134,.093],[1.029,-.066,.212,.152],[.885,-.051,.224,.16],[.72,-.074,.209,.154],[.564,-.123,.162,.126],[.472,-.123,.14,.118],[.342,-.077,.125,.11],[.211,-.037,.111,.097],[.125,-.009,.101,.091]
 ]:[
 [1.18,.007,.001,.001],[1.11,.005,.141,.112],[.989,-.005,.219,.163],[.824,-.009,.256,.17],[.678,.017,.247,.155],[.544,.073,.198,.136],[.448,.077,.163,.119],[.323,.001,.129,.101],[.231,-.037,.113,.09],[.13,-.049,.101,.09]
 ]
 shape.push([.092,ankle+.033,.134,.1],[.06,ankle+.05,.146,.11],[.025,ankle+.05,.144,.105],[.009,ankle+.04,.121,.092],[.005,ankle+.04,.001,.001])
 loft(shape.map(([y,m,r,w])=>[y,m+x,r,w]),true,weights,'leg',4,48,z,(p,f)=>{
  p.z+=s*.019*gauss((p.y-.82)/.201,(p.x-x)/.145)
 })
 const foot=new T.Group();props.add(foot);foot.matrixAutoUpdate=false
 let nail=mat(0x694e37,.41)
 for(let j=-2;j<=2;j++){
  const end=heel.x+.23-j*j*.009,zc=z+j*.041
  loft([[end-.114,.054,.001,.001],[end-.078,.057,.044,.029],[end-.026,.05,.04,.027],[end,.041,.025,.02],[end+.004,.04,.001,.001]],false,simple(id+2),'toe',2,14,zc)
  const claw=solid(foot,[end+.003,.044,zc],[.038,.013,.011],nail,p=>{
   p.y=p.y*(1-p.x)*.71-.83*p.x*p.x-1.06*p.x;p.z*=1-p.x*.75
  })
  claw.rotation.y=-j*.048
 }
 legs.push({front,s,id,hip,elbow,heel,foot})
}
function move(bones,id,origin,target,angle,yaw=0,roll=0){
 let m=bones[id].makeRotationFromEuler(new T.Euler(roll,yaw,angle,'YXZ'))
 m.setPosition(target.clone().sub(origin.clone().applyMatrix4(m)))
}
export const contacts=Array.from({length:4},()=>V())
const plants=Array(4).fill(null)
const targetV=V(),bindV=V(),upY=V(0,1,0)
// Rotate the bind vector onto the full three-dimensional IK segment.
function segment(bones,id,origin,end,from,to){
 const rest=bindV.subVectors(end,origin),dest=targetV.subVectors(to,from)
 const scale=dest.length()/rest.length()
 const q=new T.Quaternion().setFromUnitVectors(rest.normalize(),dest.normalize())
 const m=bones[id].makeRotationFromQuaternion(q).scale(V(scale,scale,scale))
 m.setPosition(from.clone().sub(origin.clone().applyMatrix4(m)))
}
const mainRig={joints,bones,plants,legs,headParts,mandible,eyes,contacts}
function walk(p,ground,terrain=ground,tracks,paw){
 joints.tone.value=p.tone||1
 solve(mainRig,p,ground,terrain,tracks,paw)
}
function solve(rig,p,ground,terrain,tracks,paw){
 const {joints,bones,plants,legs,headParts,mandible,eyes,contacts}=rig
 const size=p.size||1
 const {clock:time,phase,yaw,drive,steer}=p
 const leap=p.climb?.jump?p.climb:null
 const air=leap?.weight||0,tau=leap?.t||0
 const g=p.gait*(1-air),compression=sin(PI*(p.land||0)/.18)*(1-air)
 const spring=leap?sin(PI*min(1,leap.elapsed/(leap.duration*.135))):0
 const c=cos(yaw),s=sin(yaw)
 const tree=p.climb?.tree?p.climb:null
 const grasp=tree?.grip||0
 const climb=p.climb?.level?p.climb:null
 if(p.endedClimb){plants.fill(null);p.endedClimb=false}
 const run=(p.run||0)*(1-air),stride=p.stride||1.247
 const height=(x,z)=>p.swim||p.onBark?0:((climb?.surface||ground)(p.x+size*(x*c+z*s),p.z+size*(-x*s+z*c))-p.y)/size
 const hill=(x,z)=>{
  if(tree||p.swim||p.onBark)return 0
  if(climb)return climb.level(x)-p.y
  const base=(terrain(p.x+size*(x*c+z*s),p.z+size*(-x*s+z*c))-p.y)/size
  if(!leap)return base
  // Pitch the shoulders up on launch and lower them for forepaw contact.
  return mix(base+leap.lift,.34*x*cos(PI*tau),air)
 }
 const crossSlope=x=>atan2(hill(x,-.29)-hill(x,.29),.58)
 const level=x=>.5*(hill(x,-.22)+hill(x,.22))
 const rear=level(-.65),fore=level(.5),pitch=atan2(fore-rear,1.15)
 const react=p.recoil,side=p.side||1,back=p.front===-1?-1:1,log=p.kind==='log',stone=p.kind==='rock'
 const lean=-.102*react*back
 joints.time.value=.26*time+phase*1.12
 const a=phase*TAU,sway=sin(a-.2)*g*(1-.66*run),lift=(sin(a*2-.5)+.12*sin(4*a+.24))*g*(1-run)
 const push=run*sin(a-1.42),reach=run*cos(a-.1),bound=run*(.05+.048*cos(2*a+.58))
 const haul=tree?grasp*(-.17+.025*sin(2*a)):climb?.052*g*sin(2*a-.52):0
 const hip=V(-.65,.91,0),chest=V(.44,.94,0),head=V(.815,.93,0)
 const h=p.hunt,focus=p.focus||0
 // Account for changes in grade between the shoulder and the catch.
 const grade=h&&!h.fish?h.contact*((h.point.y-p.y)/size-fore-.7*sin(pitch)):0
 const bite=h?max(-.31,min(1.05,h.bite-1.42*grade)):max(p.noseDown||0,p.carry?.17:0)
 const load=h?.load||0,strike=h?.strike||0,brace=h?.brace||0,tug=h?.tug||0
 // Plant the other forepaw, load the hindquarters and sweep across the muzzle.
 const sw=p.swat,tHit=sw?.t||0
 const wind=smooth(0,.23,tHit)*(1-smooth(.23,.41,tHit))
 const blow=smooth(.19,.38,tHit)*(1-smooth(.45,.88,tHit))
 const follow=smooth(.35,.56,tHit)*(1-smooth(.56,.94,tHit))
 const twist=(sw?.side||0)*(.21*wind-.16*blow-.12*follow)
 const rollIn=h?h.side*(.102*h.swipe-.084*strike+.07*h.shake):twist
 const forward=-.118*wind+.217*blow-.103*load+.205*strike+.112*brace-.071*tug
 const align=h?h.offset*h.aim:-twist*.72
 const breath=.17*wind+.074*blow-.102*follow+.009*sin(time*2.35)+.14*(p.roar||0)+.07*(p.scratch||0)
 move(bones,0,hip,hip.clone().add(V(lean*.53-.049*reach+.43*forward,rear-.129*load-.043*brace-.115*spring-.086*compression-.21*grasp+bound+.052*push+.022*lift+breath*.29-.048*react,.041*sway)),
  pitch+.021*lift+.079*reach,.048*sway,crossSlope(-.65)*.78+.043*g*cos(a))
 move(bones,1,chest,chest.clone().add(V(forward+.014*lift+lean+.052*reach+(p.dig||0)*(.072+.04*cos(2*(p.rake||0))),fore-.052*spring-.131*compression-.17*bite-.054*load-.067*strike+.057*tug-.045*focus+bound-.067*push+haul-.025*lift+breath-(log?.092:.056)*react,align*.37-.037*sway+.059*side*react+(p.dig||0)*.075*sin(p.rake||0))),
  pitch-.19*bite-.021*lift-.091*reach-.071*react-.081*strike,-.033*sway-.101*side*react-align*.36,crossSlope(.5)*.8+rollIn-.051*g*cos(a))
 const neck=head.clone().applyMatrix4(bones[1])
 const sniff=pow(max(0,sin(time*.92-.87)),5)*(1-.55*g)*(1-focus)*(1-(h?.aim||0))
 const nod=log?-.31:stone?.16:.26
 move(bones,2,head,neck.add(V(-.005-.117*react-.082*grasp+.046*reach+.055*strike,-.17*bite+.119*(h?.lift||0)-.055*run-.04*reach-.018*g*sin(2*a-1.15)-.073*sniff+nod*.41*react,align*.29+.024*g*sin(a-.9)+.054*side*react)),
  pitch*(climb?.42:.8)-.033-.26*grasp-.63*bite+.15*wind-.23*blow+.32*(p.roar||0)+.129*tug+.15*(h?.lift||0)-.14*focus+.061*push+.049*g*sin(2*a+.94)-.21*sniff+nod*react,
  -.65*align-(p.look||0)+.16*(h?.shake||0)+.042*g*sin(a+.7)-.078*cos(time*.77)*(1-(h?.aim||0))-.085*sniff+.25*steer-side*react*(stone?.5:.34),
  crossSlope(.52)*.5-.052*sway+.12*side*react+rollIn+.14*(h?.shake||0))
 if(h?.contact&&!h.fish){
  // Follow the ribcage as it rolls down, distributing residual error through
  // shoulders and neck before solving the feet against the slope.
  const muzzle=V(1.157,.622,0).applyMatrix4(bones[2])
  const rib=h.deer?.46+.22*(1-smooth(-.09,.39,h.time)):.242
  const y=max(height(muzzle.x,muzzle.z)+.135,(h.point.y-p.y+rib+.135*tug-.04*h.chew)/size)
  const dy=max(-.145,min(.32,y-muzzle.y))*h.contact
  bones[1].elements[13]+=.61*dy
  bones[2].elements[13]+=dy
 }
 const hinge=V(.937,.75,0)
 move(bones,17,hinge,hinge,-(h?.jaw||0)-.31*blow-.52*(p.roar||0)-(p.haul!=null?.27:0))
 bones[17].premultiply(bones[2])
 mandible.matrix.copy(bones[17]);mandible.matrixWorldNeedsUpdate=true
 for(let i=0;i<2;i++){
  const base=V(.839,1.063,i?.191:-.191)
  move(bones,15+i,base,base,-.055+.22*run+.39*strike+.14*focus+.075*g*sin(a+.9*i)+.34*pow(max(0,sin(time*2.7+i)),22)+.73*react)
  bones[15+i].premultiply(bones[2])
 }
 headParts.matrix.copy(bones[2]);headParts.matrixWorldNeedsUpdate=true
 for(const e of eyes)e.scale.y=1-.96*max(pow(max(0,cos(time*1.53)),680),smooth(.72,.93,p.impact),h?.fish?smooth(.78,1,strike):0)
 legs.forEach(({front,s:sideLeg,id,hip,elbow,heel,foot},i)=>{
  // Phase shifts pair the hind limbs, then the forelimbs in a gallop.
  const bias=mix((sideLeg<0?.5:0)+(front?.8:0),(sideLeg<0?.89:0)+(front?.53:0),run)
  let t=(phase+bias)%1
  const stance=mix(.642,.32,run)
  let swing=sat((t-stance)/(1-stance)),arc=sin(PI*swing)*g
  let dist=stride*(stance*.5-t+smooth(0,1,swing))*g
  const offsetX=heel.x+(front?.026:0),offsetZ=heel.z
  let x=offsetX+dist*(drive+offsetZ*steer*1.16)
  let z=offsetZ+sideLeg*.025*arc-dist*steer*offsetX*1.36
  // Save contacts in world coordinates. In a turn the locked paw curves
  // relative to the body, while its contact patch stays still on the ground.
  let plant=plants[i]
  if(!plant||t<plant.phase||g<.08){
   plant=plants[i]={x:p.x+size*(x*c+z*s),z:p.z+size*(-x*s+z*c),yaw,phase:t}
  }
  plant.phase=t
  const blend=smooth(.08,.72,g)*(1-smooth(0,.32,swing))
  let ax=(plant.x-p.x)/size,az=(plant.z-p.z)/size
  const wx=ax*c-az*s,wz=ax*s+az*c
  x=mix(x,max(offsetX-.475,min(offsetX+.475,wx)),blend)
  z=mix(z,max(offsetZ-.181,min(offsetZ+.181,wz)),blend)
  let reachY=-Infinity
  if(climb){
   const {stops,off}=climb.lanes.find(v=>v.front===front&&v.side===sideLeg)
   const d=climb.d+off
   let k=1
   while(k<stops.length-1&&stops[k]<d)k++
   const start=stops[k-1],end=stops[k]
   const shift=sideLeg*(front?-.103:.103)
   swing=smooth(.14+shift,.86+shift,(d-start)/(end-start))
   arc=sin(PI*swing)
   x=mix(start,end,swing)-climb.d
   z=offsetZ+sideLeg*.036*arc
   const low=climb.point(start,z),high=climb.point(end,z)
   reachY=mix(low,high,high>low?smooth(0,.62,swing):smooth(.38,1,swing))-p.y+.113
  }
  // Stretch the hind legs at takeoff, tuck, then reach for the landing.
  const tuck=sin(PI*tau),extend=smooth(.41,.89,tau)
  if(leap){
   const reach=front?.16-.29*tuck+.32*extend:-.35+.48*tuck+.12*extend
   x=mix(x,offsetX+reach+sideLeg*.041,air)
   z=mix(z,offsetZ+sideLeg*.038*tuck,air)
  }
  // Wind up the near paw while the opposite shoulder supports the weight.
  // Compute terrain contacts after extending the forelegs to keep pads grounded.
  let raise=0,curl=0
  if(h&&front){
   const lead=sideLeg===h.side
   const sweep=lead?h.swipe:.29*load
   x+=(lead?.43:.24)*h.reach-.085*sweep
   z+=sideLeg*(.127*sweep+.061*brace)+align*(lead?.52:.28)
   if(lead&&h.fish){
    const pathY=(h.point.y-p.y)/size-.15
    raise=max(0,pathY-height(x,z))*h.strike
   }
   raise+=(lead?(h.fish?.57:.42):.28)*sweep+.134*sin(PI*h.brace)*smooth(.33,.56,h.time)
   curl=-.76*sweep-.21*strike
  }
  if(sw&&front&&sideLeg===sw.side){
   const up=smooth(.025,.25,tHit)*(1-smooth(.43,.86,tHit))
   x+=.13*wind+.84*blow+.095*follow
   z+=sideLeg*(.47*wind-.17*blow-.27*follow)
   raise+=.81*up-.19*follow*(1-smooth(.54,.77,tHit))
   curl+=.69*wind-.51*blow-.44*follow
  }
  let toe=height(x+.21,z),pad=height(x-.068,z)
  let slope=atan2(toe-pad,.278),roll=atan2(height(x+.05,z-.086)-height(x+.05,z+.086),.172)
  roll=max(-.54,min(.54,roll));slope=max(-.62,min(.62,slope))
  let liftY=arc*(climb?.185:mix(front?.142:.116,front?.31:.265,run))*(1+.12*cos(PI*swing))
  // Raise the swing over a convex crest, even if the endpoints are level.
  liftY+=arc*max(0,height(x+.28*drive,z)-height(x,z))*.48
  liftY+=raise
  let tilt=curl+slope*(1-arc*.72)+arc*(-.202-.435*cos(PI*swing))*drive
  if(leap){
   tilt=mix(tilt,front?-.74*tuck+.19*extend:-.64+.32*extend,air)
   roll*=1-air
  }
  const footYaw=climb||tree?0:(blend*(plant.yaw-yaw)-sideLeg*.035*arc)*(1-air)
  const orient=new T.Quaternion().setFromEuler(new T.Euler(roll,footYaw,tilt,'YXZ'))
  let ankleY=height(x,z)+.113
  for(const f of [-.072,.048,.193])for(const w of [-.059,.059]){
   const sole=V(f,-.113,w).applyQuaternion(orient)
   const u=x+sole.x,v=z+sole.z
   ankleY=max(ankleY,height(u,v)-sole.y)
   if(leap)ankleY=max(ankleY,leap.crown(p.x+u*c+v*s,p.z-u*s+v*c)-p.y-sole.y+.045)
  }
  if(leap){
   const fold=front?.21*(1-extend)+.19*tuck:.087+.23*tuck
   liftY=mix(liftY,max(0,.113+fold-ankleY),air)
  }
  if(tree){
   // The trunk becomes the support plane in the rearing animal's frame.
   // Stagger the four grips and replay the same contacts on the way down.
   const radius=tree.bark,spread=min(.216,radius*.79)
   const phase=tree.rise/.83+(sideLeg<0?.5:0)+(front?.72:0)
   const phaseAt=f=>.83*(.36-f+smooth(.72,1,f))
   const f=phase%1
   const q=smooth(.72,1,f)
   const reach=phaseAt(f)*smooth(0,.27,tree.rise)
   const grab=sin(PI*q)*smooth(0,.27,tree.rise)
   const angle=p.tilt
   x=offsetX+reach+grasp*(front?.105:.041)
   z=sideLeg*mix(abs(offsetZ),spread+.028*grab,grasp)
   const arcR=Math.sqrt(max(.0001,radius*radius-spread*spread))
   const gripY=arcR-radius*.84+.104
   const plantY=(tree.base-p.y-x*sin(angle)+.113)/max(.2,cos(angle))
   const contact=front?smooth(0,.41,grasp):smooth(.11,.79,grasp)
   ankleY=mix(max(plantY,-.12),gripY,contact)
   liftY=.11*grab+.13*sin(PI*contact)
   if(tree.stage==='snap'){
    // Withdraw the paws from the severed trunk and reach down before impact.
    const u=tree.fall||0,fold=sin(PI*u)
    const free=smooth(0,.27,u)
    x+=free*fold*(front?.32:-.16)
    ankleY=mix(ankleY,max(height(x,z)+.113,.113+(front?.095:.18)*fold),free)
    liftY+=.044*fold
   }
   roll=-sideLeg*contact*atan2(spread,arcR)*.66
   tilt=.23*sin(PI*grasp)-.14*grab
  }
  if(front&&p.scratch){
   const f=.5+.5*cos(p.signal*13+(sideLeg>0?PI:0))
   x+=.61*p.scratch
   liftY+=p.scratch*(.38+.52*f)
   tilt+=p.scratch*(1.1-.58*f)
  }
  if(front&&p.dig){
   const f=((p.rake/TAU+(sideLeg>0?.5:0))%1)
   const throwBack=smooth(.08,.54,f),extend=smooth(.54,.98,f)
   x+=p.dig*(.425-.62*throwBack+.62*extend)
   z+=sideLeg*.15*sin(PI*throwBack)*p.dig
   ankleY=height(x,z)+.113
   liftY+=p.dig*(.22*sin(PI*extend)+.075*(1-throwBack))
   tilt-=p.dig*(.27*sin(PI*throwBack)+.46*sin(PI*extend))
  }
  const target=V(x,max(reachY,ankleY)+liftY,z)
  const base=hip.clone().applyMatrix4(bones[front?1:0])
  base.x+=(x-offsetX)*(front?.30:.23)
  base.y+=g*.024*sin(t*TAU-.58)
  const delta=target.clone().sub(base),d=delta.length(),l1=hip.distanceTo(elbow),l2=elbow.distanceTo(heel)
  const scale=max(1,d/(l1+l2-.004)),axis=delta.normalize()
  const along=(d*d+(l1*l1-l2*l2)*scale*scale)/(2*d)
  const pole=V(front?-1:1,0,sideLeg*.108)
  pole.addScaledVector(axis,-pole.dot(axis)).normalize()
  const mid=base.clone().addScaledVector(axis,along).addScaledVector(pole,sqrt(max(.0002,sq(l1*scale)-along*along)))
  segment(bones,id,hip,elbow,base,mid);segment(bones,id+1,elbow,heel,mid,target)
  move(bones,id+2,heel,target,tilt,footYaw,roll)
  foot.matrix.copy(bones[id+2]);foot.matrixWorldNeedsUpdate=true
  contacts[i].set(x+.055,liftY,z)
  // Record only the first grounded frame of each locked paw.
  if((tracks||paw)&&!plant.pressed&&g>.09&&t<stance&&liftY<.019&&!p.climb&&!p.swim&&!p.onBark&&!p.dig){
   plant.pressed=true
   const u=(x+.055)*size,v=z*size
   const px=p.x+u*c+v*s,pz=p.z-u*s+v*c
   if(!p.onIce)tracks?.stamp(px,pz,yaw+footYaw,front?0:1,size,rig===mainRig)
   paw?.(px,pz,sideLeg,front)
  }
 })
}
function mesh(data,fibre){
 let g=fibre?new T.InstancedBufferGeometry():new T.BufferGeometry()
 if(fibre){
  g.setAttribute('position',new T.Float32BufferAttribute([-1,0,0,1,0,0,-.81,.32,1,.81,.32,1,-.46,.69,-1,.46,.69,-1,0,1,0],3))
  g.setIndex([0,1,2,2,1,3,2,3,4,4,3,5,4,5,6]);g.instanceCount=data.thickness.length
 }else g.setIndex(elements)
 for(let [key,array] of Object.entries(data)){
  const size=key==='thickness'?1:3
  g.setAttribute(key,fibre?new T.InstancedBufferAttribute(new Float32Array(array),size):new T.Float32BufferAttribute(array,size))
  array.length=0
 }
 const obj=new T.Mesh(g,surfaceMaterial(fibre));obj.frustumCulled=false
 return obj
}
// One texel per guard hair or skin vertex. Four moisture samples along
// each shaft follow that same strand through walking, climbing and drying.
function moisture(skin,fur){
 const width=1024,offset=fur.instanceCount,count=skin.attributes.position.count
 const rows=Math.ceil((offset+count)/width),stride=width*rows*4
 const data=new Float32Array(stride*3)
 function fill(attr,start,layer){
  const a=attr.array
  for(let i=0,k=layer*stride+start*4;i<a.length;i+=3,k+=4){
   data[k]=a[i];data[k+1]=a[i+1];data[k+2]=a[i+2]
  }
 }
 fill(fur.attributes.root,0,0);fill(fur.attributes.joint,0,1);fill(fur.attributes.axis,0,2)
 fill(skin.attributes.position,offset,0);fill(skin.attributes.joint,offset,1)
 const atlas=new T.DataTexture(data,width,rows*3,T.RGBAFormat,T.FloatType)
 atlas.needsUpdate=true
 const rt=()=>new T.WebGLRenderTarget(width,rows,{depthBuffer:false,minFilter:T.NearestFilter,magFilter:T.NearestFilter})
 let from=rt(),to=rt()
 joints.skinOffset.value=offset
 const scene=new T.Scene(),eye=new T.OrthographicCamera(-1,1,1,-1,0,1)
 const U={pose:joints.pose,bindData:{value:atlas},previous:{value:null},bearWorld:{value:new T.Matrix4()},
  surge:{value:0},clockTime:{value:0},dry:{value:0},inStream:{value:false},clearHistory:{value:true}}
 const mat=new T.ShaderMaterial({uniforms:U,depthWrite:false,depthTest:false,
  vertexShader:`void main(){gl_Position=vec4(position.xy,0.,1.);}`,
  fragmentShader:`
  uniform sampler2D bindData,previous;
  uniform mat4 pose[18],bearWorld;
  uniform bool clearHistory,inStream;
  uniform float clockTime,dry;
  ${waterGLSL}
  float dipped(vec3 pt){
   return 1.-smoothstep(-.003,.003,pt.y-riverLevel(pt.xz,clockTime));
  }
  void main(){
   ivec2 uv=ivec2(gl_FragCoord.xy),stepRow=ivec2(0,${rows});
   vec4 state=clearHistory?vec4(0.):max(vec4(0.),texelFetch(previous,uv,0)-dry);
   if(inStream){
    vec3 pair=texelFetch(bindData,uv+stepRow,0).xyz;
    mat4 m=bearWorld*(pose[int(pair.x)]*(1.-pair.z)+pose[int(pair.y)]*pair.z);
    vec3 pt=(m*vec4(texelFetch(bindData,uv,0).xyz,1.)).xyz;
    vec3 d=mat3(m)*texelFetch(bindData,uv+2*stepRow,0).xyz;
    state=max(state,vec4(dipped(pt),dipped(pt+.32*d),dipped(pt+.69*d),dipped(pt+d)));
   }
   gl_FragColor=state;
  }`})
 scene.add(new T.Mesh(new T.PlaneGeometry(2,2),mat))
 let last=-1,until=-1
 return (renderer,body,p)=>{
  U.surge.value=p.surge||0
  const near=!p.onIce&&bankDistance(p.x,p.z)<3.8&&p.y<water+U.surge.value+1.4
  const stamp=Math.floor(p.clock*10)
  if(near)until=p.clock+26
  if(!near&&p.clock>until){joints.hasWet.value=false;last=-1;return}
  if(!near&&stamp===last)return
  U.previous.value=from.texture;U.bearWorld.value.copy(body.matrixWorld)
  U.dry.value=max(0,stamp-last)/255;U.clearHistory.value=last<0
  U.clockTime.value=p.clock;U.inStream.value=near;last=stamp
  renderer.setRenderTarget(to);renderer.render(scene,eye);renderer.setRenderTarget(null)
  joints.hasWet.value=true;joints.wetAtlas.value=to.texture
  const temp=from;from=to;to=temp
 }
}
// Share the player's anatomy and sample every nth strand across the whole
// coat. Each relative has its own joints, foot locks, eye and sunlight.
function lighterCoat(fur,stride,thickness){
 const lod=new T.InstancedBufferGeometry()
 lod.setIndex([0,1,2,2,1,3,2,3,6]);lod.instanceCount=Math.floor(fur.instanceCount/stride)
 for(const [key,a] of Object.entries(fur.attributes)){
  if(!a.isInstancedBufferAttribute){lod.setAttribute(key,a);continue}
  const n=a.itemSize,data=new Float32Array(lod.instanceCount*n)
  for(let i=0;i<lod.instanceCount;i++)for(let j=0;j<n;j++)
   data[i*n+j]=a.array[i*stride*n+j]*(key==='thickness'?thickness:1)
  lod.setAttribute(key,new T.InstancedBufferAttribute(data,n))
 }
 return lod
}
function relatives(skin,fur){
 const lod=lighterCoat(fur,mobile?9:7,1.9)
 return parent=>{
  const group=new T.Group(),parts=props.clone(),sun=V()
  const u={...joints,time:{value:0},pose:{value:bones.map(()=>new T.Matrix4())},
   hasWet:{value:false},wetAtlas:{value:null},localEye:{value:V()},sunDir:{value:sun},tone:{value:1}}
  function copy(geo,fibre){
   const mat=surfaceMaterial(fibre)
   mat.uniforms=u
   mat.vertexShader=mat.vertexShader.replace('float direct=transmission(p);','float direct=.85;')
   const m=new T.Mesh(geo,mat);m.frustumCulled=false;return m
  }
  const coat=copy(lod,true)
  group.add(copy(skin,false),parts,coat);parent.add(group)
  const rig={joints:u,bones:u.pose.value,plants:Array(4).fill(null),contacts:contacts.map(()=>V()),
   legs:legs.map((l,i)=>({...l,foot:parts.children[i+2]})),
   headParts:parts.children[0],mandible:parts.children[1],eyes:[]}
  const shade=new T.Mesh(new T.PlaneGeometry(2.6,1.34),new T.ShaderMaterial({
   transparent:true,depthWrite:false,vertexShader:`varying vec2 q;
   void main(){q=uv*2.-1.;gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.);}`,
   fragmentShader:`varying vec2 q;void main(){gl_FragColor=vec4(.03,.02,.01,.58*(1.-smoothstep(.0,1.,dot(q,q))));}`
  }))
  shade.rotation.x=-PI*.5;shade.position.y=.045;group.add(shade)
  return {group,jaw:rig.headParts,update(p,world,camera){
   group.position.set(p.x,p.y,p.z);group.rotation.set(0,p.yaw,p.tilt,'YXZ')
   group.scale.setScalar(p.size);group.updateMatrixWorld(true)
   const eye=u.localEye.value.copy(camera.position)
   const range=eye.distanceTo(group.position)
   coat.visible=range<(mobile?8:12)
   parts.visible=range<16
   group.worldToLocal(eye)
   sun.copy(sunWorld).applyAxisAngle(upY,-p.yaw).applyAxisAngle(V(0,0,1),-p.tilt)
   u.tone.value=p.tone
   shade.visible=!p.tilt&&!p.swim
   solve(rig,p,world.support,world.footing,parent.userData.tracks)
  }}
 }
}

export function createBear(scene,pelt){
 joints.pelt.value=pelt
 torso();face()
 for(let s of [-1,1]){leg(true,s);leg(false,s)}
 const skin=mesh(bodyData,false),fur=mesh(furData,true)
 scene.add(skin,props,fur)
 const full=fur.geometry
 let light
 function detail(reduce){
  if(reduce&&!light){
   const mat=surfaceMaterial(true)
   // The reduced coat keeps even-numbered fibres and their own wetness.
   mat.vertexShader=mat.vertexShader.replace('dampness(gl_InstanceID,','dampness(2*gl_InstanceID,')
   light={geometry:lighterCoat(full,2,1.43),material:mat}
  }
  fur.geometry=reduce?light.geometry:full
  fur.material=reduce?light.material:original
 }
 const original=fur.material
 return {walk,detail,relative:relatives(skin.geometry,fur.geometry),jaw:headParts,wet:moisture(skin.geometry,fur.geometry),cast:lightPass(skin.geometry),count:fur.geometry.instanceCount}
}
