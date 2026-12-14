import * as T from './three.module.min.js'
import {randomSeed,smooth,mix} from './world.js'
import {canopyMap,sunWorld,coatTexture} from './bear.js'

const {sin,cos,PI,max,min,abs}=Math, V=(...v)=>new T.Vector3(...v)
const cache=new Map()
const hide=new T.ShaderMaterial({
 side:T.DoubleSide,uniforms:{...canopyMap,coatMap:coatTexture,sun:{value:sunWorld},opacity:{value:1}},
 vertexShader:`
  uniform vec3 sun;
  uniform mat4 groveVP;
  uniform sampler2D grove;
  attribute vec3 pigment;
  attribute float fuzz;
  varying vec3 dye,local;
  varying float coat;
  void main(){
   vec4 p=modelMatrix*vec4(position,1.);
   vec3 norm=normalize(mat3(modelMatrix)*normal);
   vec3 view=normalize(cameraPosition-p.xyz);
   vec3 uv=(groveVP*p).xyz*.5+.5;
   float shadow=smoothstep(.00045,.0018,uv.z-texture2D(grove,uv.xy).r);
   float direct=1.-.78*shadow;
   float rim=pow(1.-clamp(dot(view,norm),.0,1.),3.);
   vec3 sky=mix(vec3(.39,.34,.3),vec3(.94,1.,1.04),.5+.5*norm.y);
   vec3 warm=vec3(1.,.772,.48);
   float sunlit=max(.0,dot(norm,sun));
   dye=pigment*(sky+warm*direct*(.13+sunlit*1.04));
   dye+=warm*direct*(rim*.34*sunlit*max(.0,fuzz)+
    pow(max(.0,dot(normalize(sun+view),norm)),50.)*max(.0,-fuzz)*.57);
   local=position;coat=fuzz;
   gl_Position=projectionMatrix*viewMatrix*p;
  }`,
 fragmentShader:`
  varying vec3 dye,local;
  varying float coat;
  uniform float opacity;
  uniform sampler2D coatMap;
  void main(){
   vec3 c=dye;
   if(coat>0.){
    vec2 uv=vec2(local.x-.48*local.y,local.y+.32*local.x+.54*local.z);
    float fibres=texture2D(coatMap,uv*vec2(1.02,1.66),-.65).g;
    float lock=texture2D(coatMap,uv*.47+.46,-.25).g;
    c*=clamp(.39+1.23*fibres+.84*lock,.53,1.41);
   }
   float fog=1.-exp(-.024*gl_FragCoord.z/gl_FragCoord.w);
   gl_FragColor=vec4(mix(c,vec3(.39,.493,.5),fog),opacity);
  }`})
// Bake each moving part once. Rings follow the spine, jaw, ear rim or joint
// line. Guard hairs are tapered triangles with their roots on the skin.
function part(seed){
 const pos=[],rgb=[],idx=[],normal=[],fuzz=[],rand=randomSeed(seed)
 function vertex(p,n,dye,fur){
  pos.push(...p.toArray());normal.push(...n.toArray());rgb.push(...dye.toArray());fuzz.push(fur)
  return fuzz.length-1
 }
 function tube(rows,base,belly=base,length=0,n=16,pattern=null){
  const spine=new T.CatmullRomCurve3(rows.map(([x,y,z])=>V(x,y,z)))
  const radius=new T.CatmullRomCurve3(rows.map((r,i)=>V(r[3],r[4],i)) ,false,'catmullrom')
  const upper=new T.Color(base).convertLinearToSRGB(),lower=new T.Color(belly).convertLinearToSRGB()
  const rings=(rows.length-1)*3,first=fuzz.length
  for(let i=0;i<=rings;i++){
   const t=i/rings,o=spine.getPoint(t),d=spine.getTangent(t),r=radius.getPoint(t)
   const a=V(-d.y,d.x,0).normalize(),b=V().crossVectors(d,a).normalize()
   const dr=radius.getTangent(t),scale=(rows.length-1)/max(.001,spine.getLength())
   for(let j=0;j<n;j++){
    const u=j*PI*2/n,l=cos(u),w=sin(u)
    const p=o.clone().addScaledVector(a,l*max(.0003,r.x)).addScaledVector(b,w*max(.0003,r.y))
    const norm=a.clone().multiplyScalar(l*max(.001,r.y)).addScaledVector(b,w*max(.001,r.x)).normalize()
    norm.addScaledVector(d,-scale*(dr.x*l*l+dr.y*w*w)/max(.01,dr.z)).normalize()
    const shade=lower.clone().lerp(upper,smooth(-.82,.38,l))
    if(pattern)pattern(shade,t,l,w,p)
    shade.multiplyScalar(.94+rand()*.1)
    const k=vertex(p,norm,shade,length>0?1:length)
    const next=first+i*n+(j+1)%n
    if(i>0)idx.push(k-n,next-n,k,k,next-n,next)
   }
  }
  if(length<=0)return
  const p=V(),norm=V(),dye=new T.Color()
  for(let i=0;i<rings;i++)for(let j=0;j<n;j++){
   const k=first+i*n+j,m=first+i*n+(j+1)%n
   const root=V().fromArray(pos,3*k),along=V().fromArray(pos,3*(k+n)).sub(root)
   const side=V().fromArray(pos,3*m).sub(root)
   const count=Math.floor(min(32,V().crossVectors(along,side).length()*4800)+rand())
   for(let h=0;h<count;h++){
    const u=rand(),v=rand()
    p.copy(root).addScaledVector(along,u).addScaledVector(side,v)
    if(u+v>1)p.addScaledVector(V().fromArray(pos,3*(m+n)).sub(root).sub(along).sub(side),u+v-1)
    norm.fromArray(normal,k*3).lerp(V().fromArray(normal,3*m),v).normalize()
    const axis=V(-.88,-.62,0).addScaledVector(norm,.88*norm.x+.62*norm.y).normalize()
    const sideways=V().crossVectors(axis,norm).normalize()
    const len=length*(.55+.72*rand()),width=min(.0045,length*.19)*(.51+rand()*.6)
    const tip=p.clone().addScaledVector(axis,len).addScaledVector(norm,len*(.28+rand()*.4)).addScaledVector(sideways,(rand()-.5)*len*.6)
    dye.fromArray(rgb,3*k).multiplyScalar(.69+.37*rand())
    const id=vertex(p.clone().addScaledVector(sideways,-width),norm,dye,1)
    vertex(p.clone().addScaledVector(sideways,width),norm,dye,1)
    vertex(tip,norm,dye.multiplyScalar(1.33),1.6)
    idx.push(id,id+1,id+2)
   }
  }
 }
 function oval(x,y,z,l,h,w,c,gloss=0){
  tube(Array.from({length:7},(_,i)=>{
   const a=i/6*PI
   return [x-l*cos(a),y,z,h*sin(a),w*sin(a)]
  }),c,c,gloss,12)
 }
 function build(){
  const g=new T.BufferGeometry()
  for(const [key,data] of Object.entries({position:pos,normal,pigment:rgb,fuzz}))
   g.setAttribute(key,new T.Float32BufferAttribute(data,key==='fuzz'?1:3))
  g.setIndex(idx);g.computeBoundingSphere()
  return g
 }
 return {tube,oval,build}
}
function anatomy(kind){
 const white=kind==='white',deer=white||kind==='deer',wolf=kind==='wolf',hare=!wolf&&!deer
 const tawny=white?0xeee6ce:deer?0x93603e:wolf?0x827766:0x866f55
 const dark=white?0x756556:deer?0x4b2d1f:wolf?0x302d2c:0x3c3028,cream=white?0xfff9ec:deer?0xd4b592:0xd9ccb1
 const trim=new T.Color(dark).convertLinearToSRGB()
 const body=part(982),face=part(921),feet=[]
 const spine=deer?[
 [-.82,1,0,.03,.03],[-.72,1.02,0,.233,.21],[-.52,1.023,0,.322,.293],[-.28,.985,0,.308,.26],
 [.06,.948,0,.314,.257],[.33,.977,0,.36,.287],[.494,1.054,0,.301,.248],
 [.628,1.225,0,.214,.195],[.715,1.438,0,.157,.142],[.82,1.627,0,.142,.126],[.9,1.681,0,.083,.086]
 ]:wolf?[
 [-.634,.646,0,.05,.052],[-.496,.66,0,.196,.165],[-.269,.655,0,.19,.146],[.015,.624,0,.22,.187],
 [.26,.64,0,.275,.208],[.4,.736,0,.239,.201],[.475,.86,0,.181,.166],[.594,.943,0,.137,.12]
 ]:[
 [-.409,.255,0,.036,.047],[-.314,.281,0,.166,.146],[-.17,.302,0,.194,.154],
 [.018,.263,0,.163,.136],[.134,.264,0,.134,.112],[.219,.367,0,.1,.092],[.244,.406,0,.064,.071]]
 body.tube(spine,tawny,cream,wolf?.062:hare?.027:.023,28,(col,t,l,w,p)=>{
  const ridge=smooth(.15,.94,l)*(.5+.18*sin(14*p.x+7*w))
  col.lerp(trim,ridge*(wolf?1.27:.66))
  if(hare)col.multiplyScalar(.91+.14*sin(t*53+w*25))
  if(deer&&t<.14&&l<.13)col.lerp(new T.Color(.89,.82,.71),.78)
 })
 if(wolf)body.tube([[-.48,.745,0,.048,.045],[-.652,.641,0,.084,.085],[-.801,.44,0,.084,.081],[-.976,.3,0,.062,.06],[-1.103,.294,0,.004,.004]],0x62584f,0x948572,.054,16,(c,t)=>c.lerp(trim,smooth(.58,.98,t)))
 else if(hare)body.tube([[-.49,.307,0,.01,.01],[-.439,.285,0,.058,.052],[-.371,.273,0,.031,.042]],0xb4a089,0xffefd7,.026)
 else body.tube([[-.714,1.17,0,.03,.04],[-.829,1.075,0,.052,.054],[-.861,.936,0,.023,.02]],0xf8e2c7,0x92603e,.024)
 const skull=hare?[[-.162,-.021,0,.024,.021],[-.097,.013,0,.129,.124],[.006,.002,0,.146,.131],[.116,-.029,0,.108,.103],[.19,-.065,0,.065,.073],[.221,-.066,0,.024,.034]]:
 [[-.17,0,0,.037,.038],[-.105,.007,0,.162,.13],[.016,.005,0,.184,.146],[.113,-.012,0,.137,.119],[.199,-.058,0,.092,.084],[.302,-.089,0,.07,.07],[.348,-.087,0,.038,.06]]
 face.tube(skull,tawny,cream,.014,24,(c,t,l,w)=>{
  if(t>.31)c.lerp(trim,smooth(.2,.8,l)*.48)
  if(t>.61&&l>-.43)c.lerp(trim,smooth(.61,.88,t)*.86)
  if(wolf)c.lerp(trim,.73*smooth(.0,.54,l)*smooth(.09,.73,abs(w)))
  if(wolf&&l<-.07)c.lerp(new T.Color(.9,.845,.755),.53)
 })
 const ex=hare?.065:.079,ey=hare?.021:.033,ez=hare?.111:.124
 face.oval(hare?.214:.336,hare?-.048:-.073,0,hare?.024:.036,hare?.017:.034,hare?.028:.062,hare?0x553735:0x1d1b19,-.43)
 for(const s of [-1,1]){
  const ear=hare?.456:deer?.316:.325,side=hare?.222:deer?.309:.137
  const back=hare?-.219:deer?-.194:-.058
  face.tube([[-.059,.091,.072*s,.04,.034],[-.087,.145,.096*s,.046,.069],[back*.74,ear*.7,side*s*.77,.033,.059],[back,ear*.94,side*s,.012,.021],[back-.007,ear,side*s,.003,.003]],dark,tawny,.012,16,(c,t,l,w)=>{
   if(l<-.38&&t>.13&&t<.87)c.setRGB(.36,.222,.176)
   if(t>.79)c.lerp(trim,.86)
  })
  face.oval(ex-.005,ey+.007,s*(ez-.008),.053,.035,.021,hare?0xab855e:0x523c2d)
  face.tube([[ex+.001,ey-.017,s*(ez+.001),.003,.002],[ex+.031,ey-.021,s*(ez+.002),.008,.004],[ex+.085,ey-.054,s*(ez-.022),.001,.002]],dark,dark,0,6)
  face.oval(ex,ey,s*ez,.034,.023,.014,0x211711)
  face.oval(ex+.005,ey,s*(ez+.009),.022,.018,.012,0x482919,-.77)
  face.oval(ex+.009,ey+.001,s*(ez+.014),.016,.014,.009,0x0d0b09,-.65)
  face.oval(ex+.017,ey+.009,s*(ez+.024),.005,.004,.003,0xeaf0f0)
  const lip=hare?.19:.301
  face.tube([[lip-.109,-.096,s*.088,.002,.001],[lip-.05,-.105,s*.082,.004,.003],[lip,-.114,s*.063,.002,.002]],dark,dark,0,6)
  if(deer){
   const antler=(p)=>face.tube(p.map(([x,y,z,r])=>[x,y,s*z,r,r]),0xa18769,0x65503a,0,9,(c,t)=>c.multiplyScalar(.87+.43*t))
   antler([[-.013,.129,.081,.033],[-.041,.22,.126,.024],[-.126,.336,.19,.022],[-.154,.493,.31,.017],[-.053,.637,.369,.011],[.039,.701,.38,.001]])
   antler([[-.057,.248,.14,.017],[.053,.316,.172,.011],[.157,.421,.188,.001]])
   antler([[-.142,.418,.257,.015],[-.031,.54,.27,.012],[.064,.647,.249,.001]])
   antler([[-.123,.54,.337,.013],[-.171,.653,.421,.009],[-.132,.762,.454,.001]])
  }
 }
 for(const front of [true,false]){
  const limb=part(front?481:912),h=deer?.898:wolf?.62:.237
  const w=deer?.095:wolf?.081:.047,f=front?1:-1
  const profile=[[0,.24,.31],[0,.14,front?.94:1.12],[0,.035,front?1.17:1.5],[-.38*f,-.2,front?.83:1.38],
   [-.74*f,-.335,.63],[.18*f,-.566,.496],[.23*f,-.625,.49],[-.02*f,-.81,.309],[.04,-.91,.37],[.32,-.971,.46]]
  limb.tube(profile.map(([x,y,r])=>[x*w,y*h,0,r*w,r*w*.77]),tawny,cream,hare?.012:.016,14,(col,t)=>col.lerp(trim,.6*smooth(.42,.86,t)))
  if(deer){
   for(const s of [-1,1])limb.oval(.048,-h+.036,s*.026,.084,.04,.025,0x292321)
  }else{
   const r=hare&&!front?.095:w*1.12
   limb.oval(.038,-h+.46*w,0,r,w*.51,w*.68,hare?cream:0x988675)
   for(let j=-1;j<=1;j++)limb.oval(.032+r*.74,-h+.31*w,j*w*.379,.36*w,.318*w,.24*w,tawny)
  }
  feet.push(limb.build())
 }
 return {body:body.build(),face:face.build(),feet}
}
export function animalModel(scene,kind){
 if(!cache.has(kind))cache.set(kind,anatomy(kind))
 const geo=cache.get(kind),deer=kind==='deer'||kind==='white',wolf=kind==='wolf'
 const g=new T.Group(),body=new T.Group(),head=new T.Group(),legs=[]
 scene.add(g);g.add(body);body.add(head)
 body.add(new T.Mesh(geo.body,hide));head.add(new T.Mesh(geo.face,hide))
 head.position.set(deer?.87:wolf?.602:.242,deer?1.683:wolf?.964:.406,0)
 if(!deer&&!wolf)head.scale.setScalar(.78)
 for(const s of [-1,1])for(const front of [true,false]){
  const limb=new T.Group(),f=front?1:-1
  limb.position.set(deer?(front?.446:-.544):wolf?.34*f:front?.149:-.22,deer?.898:wolf?.62:.237,(deer?.163:wolf?.107:.096)*s)
  limb.add(new T.Mesh(geo.feet[front?0:1],hide));body.add(limb)
  legs.push({limb,front,s,f})
 }
 return {g,body,head,legs}
}
