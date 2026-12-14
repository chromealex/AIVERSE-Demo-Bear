import * as T from './three.module.min.js'
import {bankDistance,distance,shape,clamp,smooth,mix,randomSeed,earthwork} from './world.js'
const {cos,sin,abs,max,min,hypot,PI}=Math
const V=(...v)=>new T.Vector3(...v)
const gap=(a,b)=>Math.atan2(sin(a-b),cos(a-b))
export function spot(world,p,locked=false){
 if(bankDistance(p.x,p.z)<2.4)return null
 const nearby=world.near(p.x,p.z)
 let best=null,high=-Infinity
 // Look for a dry uphill bank, preferably beside mature roots. Keep a
 // body-width path open behind the entrance and a clear turning circle.
 for(let i=0;i<(locked?1:32);i++){
  const yaw=p.yaw+i*PI/16,dx=cos(yaw),dz=-sin(yaw)
  const x=p.x+dx*2.52,z=p.z+dz*2.52
  const y=world.ground(x,z),front=world.ground(p.x+dx,p.z+dz)
  if(bankDistance(x,z)<2.65||y-front<-.065||y-front>.59)continue
  if(nearby.some(o=>distance(o,x,z)<1.32||distance(o,p.x+dx*1.25,p.z+dz*1.25)<.87))continue
  const tilt=abs(world.ground(x-dz,z+dx)-world.ground(x+dz,z-dx))
  if(tilt>.56||abs(p.y-front)>.36)continue
  const roots=nearby.some(o=>o.type==='tree'&&o.width>.21&&distance(o,x,z)<2.16)
  const rise=world.ground(x+dx,z+dz)-front
  if(!roots&&rise<.13||rise<-.14||rise>.96)continue
  const score=min(.55,rise)+.24*Number(roots)-.55*tilt-.04*abs(gap(yaw,p.yaw))-.33*max(0,cos(yaw))
  if(score<=high)continue
  const work={x:p.x,z:p.z}
  const site={x,y,z,work,dx,dz,yaw,roots,progress:0}
  const grass=forage(world,site)
  if(!grass||!approach(world,p,work,site))continue
  high=score;best={...site,grass}
 }
 return best
}
function forage(world,site){
 const {work,yaw}=site
 // Find reachable dry litter, with no climb or stream crossing on the return leg.
 for(const d of [5.4,4.2,3.3,2.7])for(let i=0;i<19;i++){
  const a=yaw+PI+(i%2?1:-1)*Math.ceil(i/2)*.195
  const dx=cos(a),dz=-sin(a)
  let clear=true
  for(let l=.3;l<=d+.35;l+=.32){
   const x=work.x+dx*l,z=work.z+dz*l
   if(bankDistance(x,z)<1.3||world.near(x,z).some(o=>distance(o,x,z)<.97)){clear=false;break}
  }
  if(clear){
   const x=work.x+dx*d,z=work.z+dz*d
   return {x,z,y:world.ground(x,z)}
  }
 }
}
export const denReach=6.6
export function approach(world,p,target,site,entrance=null){
 const start=p.yaw,yaw=site?site.yaw:Math.atan2(p.z-target.z,target.x-p.x)
 // Walk the last short distance to line up the digging paws with the cut.
 const end=site?target:{x:target.x-cos(yaw)*1.02,z:target.z+sin(yaw)*1.02}
 const length=hypot(end.x-p.x,end.z-p.z),angle=gap(yaw,start)
 const steps=max(12,Math.ceil(length/.16))
 for(let i=0;i<=steps;i++){
  const t=i/steps,u=mix(p.x,end.x,t),v=mix(p.z,end.z,t),a=start+angle*t
  if(entrance&&bankDistance(u,v)<.2)return null
  if(world.near(u,v).some(o=>{
   // A marked den has an invisible collision circle before the first scoop.
   // Allow the bear to turn at its lip, never to walk through the mound.
   if(o.type==='den'&&o.site===entrance&&hypot(u-o.x,v-o.z)>1.75)return false
   return shape.some(([f,r])=>distance(o,u+f*cos(a),v-f*sin(a))<r-.005)
  }))return null
 }
 return {x:p.x,z:p.z,end,yaw:start,angle,duration:max(.27,abs(angle)*.39,length/.93),elapsed:0}
}
// If turning and walking at once brushes a tree, back into the open
// space in front of the entrance first, then turn to face the cut.
export function denPath(world,p,site){
 const {work,dx,dz,yaw}=site
 const direct=approach(world,p,work,site,site)
 if(direct)return direct
 for(const back of [0,.9,1.65])for(const side of [0,.85,-.85]){
  const mid={x:work.x-dx*back-dz*side,z:work.z-dz*back+dx*side}
  for(const angle of [p.yaw,yaw,Math.atan2(p.z-mid.z,mid.x-p.x)]){
   const first=approach(world,p,mid,{yaw:angle},site)
   if(!first)continue
   const last=approach(world,{...mid,yaw:angle},work,site,site)
   if(last)return {...first,next:last}
  }
 }
 return null
}
// Dry blades with curved tips, fallen leaves and forked twigs. The same
// material appears on the forest floor, in the jaws and inside the chamber.
function straw(rand,count,bed=false){
 const verts=[],colors=[],indices=[]
 function strip(x,y,z,dx,dz,width,hue,height){
  const k=verts.length/3,scale=width/(hypot(dx,dz)||1)
  for(let i=0;i<=4;i++){
   const t=i/4,f=sin(t*PI),w=scale*(.18+f*.82)
   for(const s of [-1,1]){
    verts.push(x+t*dx+s*dz*w,y+f*height+t*height*.26,z+t*dz-s*dx*w)
    const b=hue*(.76+.22*t+.09*s)
    colors.push(b,b*(.59+.19*t),b*.31)
   }
   const j=k+i*2
   if(i)indices.push(j-2,j-1,j,j,j-1,j+1)
  }
 }
 for(let i=0;i<count;i++){
  const a=rand()*6.28,d=rand()**.5,r=bed?.69:.36
  const x=cos(a)*r*d,z=sin(a)*r*d,y=rand()*.12*(1.08-d*d)
  const b=a+1.9*rand(),l=.09+.29*rand()
  strip(x,y,z,l*cos(b),l*sin(b),i%4?.005+.008*rand():.026+.024*rand(),.29+.59*rand(),.036+rand()*.096)
 }
 const g=new T.BufferGeometry()
 g.setAttribute('position',new T.Float32BufferAttribute(verts,3))
 g.setAttribute('color',new T.Float32BufferAttribute(colors,3));g.setIndex(indices)
 return new T.Mesh(g,new T.MeshBasicMaterial({vertexColors:true,side:T.DoubleSide}))
}

export function burrow(scene,world,site,weather,jaw){
 const rand=randomSeed(819)
 const {dx,dz,work,grass,yaw}=site
 const surface=(x,z)=>world.ground(work.x+dx*x-dz*z,work.z+dz*x+dx*z)
 const g=new T.Group();scene.add(g)
 g.position.set(work.x,0,work.z);g.rotation.y=yaw
 const {velvet,bark,carpet}=scene.userData.shelterMaps||{}
 const verts=[],indices=[],uv=[],n=52
 // A low overhanging bank follows the existing hill. Its interior runs
 // down to meet the excavated floor, with a dark recess at the back.
 const profile=[[3.24,-.62,.08,.04],[2.95,-.31,.53,.075],[2.64,.01,.76,.12],
  [2.26,.15,.87,.23],[1.84,.32,.88,.36],[1.53,.39,.83,.44],
  [1.32,.42,.84,.57],[1.23,.52,.93,.7],[1.29,.61,1.08,.88],
  [1.51,.64,1.27,.99],[1.92,.59,1.46,1],[2.32,.45,1.47,.96],
  [2.77,.32,1.43,.95],[3.17,.23,1.26,.94],[3.53,.12,1.04,.89],[3.96,-.12,.76,.76]]
 const top=(x,z)=>surface(x,z)+.64*(1-smooth(1.48,3.8,x))*Math.sqrt(max(0,1-z*z/1.94))
 for(let j=0;j<profile.length;j++){
  const [u,h,r,ao]=profile[j]
  for(let i=0;i<=n;i++){
   const a=PI*i/n,m=sin(a),f=.026*sin(13*a+j*.59)+.033*sin(6*a)+.038*(rand()-.5)
   const z=(r+f)*cos(a),x=u+.05*cos(a*7+j*.32)+.064*z+.042*rand()
   const y=surface(x,z)+(h+f)*m-.95*(1-m)**3
   verts.push(x,y,z);uv.push(ao,0)
   const k=i+j*(n+1)
   if(i*j)indices.push(k-n-2,k-1,k,k-n-2,k,k-n-1)
  }
 }
 // Tapered branching roots follow the bank instead of framing a doorway.
 function root(x,z,tx,tz,r,depth){
  const points=[]
  for(let j=0;j<=6;j++){
   const t=j/6,u=mix(x,tx,t)+.084*sin(8*t),v=mix(z,tz,t)+.061*sin(10*t)
   points.push(V(u,top(u,v)+.048*sin(13*t)-.24*t**4,v))
  }
  const path=new T.CatmullRomCurve3(points)
  const tube=new T.TubeGeometry(path,24,1,7,false),base=verts.length/3
  for(const a of tube.index.array)indices.push(base+a)
  const attr=tube.attributes.position
  for(let i=0;i<attr.count;i++){
   const t=Math.floor(i/8)/24
   const pt=path.getPointAt(t).addScaledVector(V().fromBufferAttribute(tube.attributes.normal,i),r*(1-.89*t))
   verts.push(pt.x,pt.y,pt.z);uv.push(.84,1)
  }
  tube.dispose()
  if(depth>0)for(let i=0;i<2;i++){
   const v=points[2+i*2]
   root(v.x,v.z,mix(v.x,tx,.76)+rand()*.45,v.z+(rand()-.5)*.84,r*.42,depth-1)
  }
 }
 for(const s of [-1,1])for(let i=0;i<3;i++)root(2.94+.37*rand(),s*(.22+rand()),1.19+.23*rand(),s*(.75+rand()*.66),.038+.05*rand(),1)
 const geom=new T.BufferGeometry()
 geom.setAttribute('position',new T.Float32BufferAttribute(verts,3))
 geom.setAttribute('uv',new T.Float32BufferAttribute(uv,2))
 geom.setIndex(indices);geom.computeVertexNormals()
 const mat=new T.ShaderMaterial({side:T.DoubleSide,
  uniforms:{...weather,velvet:{value:velvet},wood:{value:bark},soil:{value:carpet},dig:{value:0}},
  vertexShader:`
   varying vec3 p,N; varying vec2 info; uniform float dig;
   void main(){
    p=position;N=normal;info=uv;
    vec3 outcrop=p;
    outcrop.y-=.86*(1.-smoothstep(.0,.82,dig));
    gl_Position=projectionMatrix*modelViewMatrix*vec4(outcrop,1.);
   }`,
  fragmentShader:`
   varying vec3 p,N; varying vec2 info;
   uniform sampler2D velvet,wood,soil;
   uniform vec4 season;
   void main(){
    vec3 n=normalize(N);if(n.y<0.)n=-n;
    vec3 w=pow(abs(n),vec3(4.));w/=max(.001,w.x+w.y+w.z);
    vec3 grass=texture2D(velvet,p.zy).rgb*w.x+texture2D(velvet,p.zx).rgb*w.y+texture2D(velvet,p.xy).rgb*w.z;
    vec3 dirt=texture2D(soil,p.zy*.83).rgb*w.x+texture2D(soil,p.zx*.83).rgb*w.y+texture2D(soil,p.xy*.83).rgb*w.z;
    vec3 bark=texture2D(wood,p.xy*.68+p.zz*vec2(.31,.38)).rgb;
    float cover=smoothstep(.78,1.38,info.x+grass.g*.84+.19*n.y);
    vec3 albedo=mix(mix(dirt*vec3(1.,.79,.59),grass,cover),bark,info.y);
    albedo=mix(albedo,vec3(.71,.81,.89)*(.79+.49*grass.g),season.y*smoothstep(.25,1.05,n.y+grass.g*.54)*smoothstep(.6,.9,info.x));
    float light=(.59+.24*n.y+.36*max(.0,dot(n,vec3(.45,.69,-.55))))*info.x;
    gl_FragColor=vec4(albedo*light+.008,1.);
   }`})
 g.add(new T.Mesh(geom,mat))
 const patch=straw(rand,510,true),bundle=straw(rand,235),bed=straw(rand,730,true)
 patch.position.set(grass.x,grass.y+.03,grass.z);patch.scale.set(.85,1.5,.85)
 scene.add(patch);g.add(bed)
 bundle.position.set(1.195,.584,0);bundle.scale.set(.51,.68,.94)
 jaw?.add(bundle)
 const strawPos=bed.geometry.attributes.position
 for(let i=0;i<strawPos.count;i++){
  const x=1.44+strawPos.getX(i)*.78,z=strawPos.getZ(i)*.8
  strawPos.setXYZ(i,x,surface(x,z)+earthwork(x,z,1)+.036+strawPos.getY(i),z)
 }
 const crumb=new T.IcosahedronGeometry(1,1)
 const shades=[]
 for(let i=0;i<crumb.attributes.normal.count;i++){
  const lum=.13+.067*crumb.attributes.normal.getY(i)+.046*rand()
  shades.push(lum,lum*.72,lum*.47)
 }
 crumb.setAttribute('color',new T.Float32BufferAttribute(shades,3))
 const crumbs=new T.InstancedMesh(crumb,new T.MeshBasicMaterial({vertexColors:true}),72)
 crumbs.frustumCulled=false;g.add(crumbs)
 const clods=Array.from({length:72},()=>[rand(),rand(),rand()])
 const guide=new T.Mesh(new T.RingGeometry(.54,.588,56),new T.MeshBasicMaterial({
  color:0xffdf96,side:T.DoubleSide,transparent:true,opacity:.84,depthWrite:false
 }))
 guide.frustumCulled=false;scene.add(guide)
 const ring=guide.geometry.attributes.position
 const circle=ring.clone()
 const tmp=new T.Object3D(),thrown=new Map()
 let lastDig=-1,flightUntil=0
 for(let i=0;i<clods.length;i++)if(site.progress*18>Math.floor(i/4)+.24+.26*clods[i][0])thrown.set(i,-1)
 return (p,stage,lay)=>{
  const progress=site.progress
  const aim=stage==='gather'?grass:work
  const range=hypot(p.x-aim.x,p.z-aim.z)
  guide.visible=!p.working&&stage!=='home'&&range>.65&&range<19
  if(guide.visible){
   for(let i=0;i<circle.count;i++){
    const x=aim.x+circle.getX(i),z=aim.z+circle.getY(i)
    ring.setXYZ(i,x,world.support(x,z)+.043,z)
   }
   ring.needsUpdate=true
  }
  g.visible=hypot(work.x-p.x,work.z-p.z)<46
  mat.uniforms.dig.value=progress
  patch.visible=stage!=='home'&&stage!=='line'&&hypot(grass.x-p.x,grass.z-p.z)<36
  bundle.visible=stage==='line'&&lay<.32
  bed.visible=lay>.23
  if(bed.visible)bed.geometry.setDrawRange(0,24*Math.floor(730*smooth(.23,.94,lay)))
  crumbs.visible=progress>0
  if(progress===lastDig&&p.clock>flightUntil)return
  lastDig=progress
  for(let i=0;i<clods.length;i++){
   const [a,b,c]=clods[i],stroke=Math.floor(i/4),s=stroke%2?-1:1
   if(progress*18>stroke+.24+.26*a&&!thrown.has(i)){
    thrown.set(i,p.clock)
    flightUntil=p.clock+.68
   }
   const t=thrown.has(i)?clamp((p.clock-thrown.get(i))/(.39+.22*c),0,1):0
   const x=.95-(.36+a*.95)*t,z=s*(.21+(.4+.56*b)*t)
   const y=surface(x,z)+earthwork(x,z,progress)+.003+(.14+.34*c)*4*t*(1-t)
   tmp.position.set(x,y,z);tmp.rotation.set(7*t,a*7+t,c*8)
   const r=t>0?.017+.026*b:0
   tmp.scale.set(r*(1+.29*c),r*.67,r)
   tmp.updateMatrix();crumbs.setMatrixAt(i,tmp.matrix)
  }
  crumbs.instanceMatrix.needsUpdate=true
 }
}
