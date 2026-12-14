import * as T from './three.module.min.js'
import {snowTracks} from './tracks.js'
import {weather} from './seasons.js'
import {contacts,shadowUniforms,sunWorld,canopyMap} from './bear.js'
import {buildWorld,thinRadius,splitHeight,stemAt,pool,riverIndex,riverX,channel,waterGLSL,waterY,freezePoint,iceTop,iceBand,span,hash,water,bankDistance,meadow,randomSeed,trail,rockHeight,distance,smooth,clamp,mix} from './world.js'
const V=(...x)=>new T.Vector3(...x)
const {min,max,cos,sin,abs,hypot,floor,PI}=Math,TAU=2*PI
let mobile=globalThis.matchMedia?.('(pointer:coarse)').matches??false
const vertex=`
attribute vec3 info;
#ifdef TRACKS
attribute vec4 print;
varying vec3 mark;
uniform float freshSnow;
#endif
uniform float time;
uniform vec3 player;
uniform vec4 denFrame;
uniform float digging;
uniform float snowpack;
varying vec3 cut;
varying vec3 worldPos,N,meta;
varying vec2 tex;
void main(){
 vec3 p=position;
 #ifdef TRACKS
 float fill=(freshSnow-print.y)/print.z;
 float range=length(p.xz-cameraPosition.xz);
 mark=vec3(print.x,(1.-smoothstep(0.,1.,fill))*(1.-smoothstep(9.,19.,range)),print.w);
 if(fill>=1.){gl_Position=vec4(2.,2.,2.,1.);return;}
 #endif
 cut=vec3(0.);
 if(info.x==2.&&snowpack>0.){
  float land=max(smoothstep(0.,.92,uv.x),smoothstep(.515,.72,p.y));
  p.y+=.15*land*smoothstep(-.04,.91,snowpack-uv.y);
 }
 if(digging>0.&&distance(p.xz,denFrame.xy)<4.4){
  vec2 rel=p.xz-denFrame.xy;
  float x=dot(rel,denFrame.zw),z=abs(dot(rel,vec2(-denFrame.w,denFrame.z)));
  float mouth=smoothstep(.44,1.51,x)*(1.-smoothstep(2.56,3.55,x))*(1.-smoothstep(.39,.98,z));
  float spoil=(1.-smoothstep(.07,.55,abs(z-.94)))*(1.-smoothstep(.26,1.2,abs(x-.64)));
  cut=vec3(mouth,spoil,smoothstep(.7,2.1,x))*digging;
  if(info.x==2.||info.x==17.||info.x==10.)p.y+=.27*cut.y-1.11*cut.x;
 }
 #ifdef GREEN
 float tip=uv.y*uv.y*(info.x==11.?.14:info.x==12.?.083:info.x>=13.?.46:1.);
 p.x+=tip*(.048*sin(1.7*time+p.x+p.z*1.6)+.02*sin(3.1*time+p.z*4.));
 if(info.x>5.5&&info.x!=13.&&info.x!=14.){
  vec2 away=p.xz-player.xz;
  float bend=1.-smoothstep(.15,.83,length(away));
  p.xz+=normalize(away+.0001)*bend*tip*.19;
  p.y-=bend*tip*.22;
 }
 #endif
 meta=info;tex=uv;worldPos=p;N=normal;
 gl_Position=projectionMatrix*viewMatrix*vec4(p,1.);
}`
const lightCode=`
uniform sampler2D grove;
uniform mat4 groveVP;
uniform vec3 sunlight;
uniform vec4 season;
uniform float snowpack;
uniform vec2 frost;
float visibility(vec3 p){
 vec3 q=(groveVP*vec4(p,1.)).xyz*.5+.5;
 if(max(abs(q.x-.5),abs(q.y-.5))>.496)return .5;
 return 1.-smoothstep(.00045,.0018,q.z-texture2D(grove,q.xy).x);
}
vec3 fogColour(vec3 d){
 float l=max(dot(d,sunlight),0.);
 vec3 fog=mix(vec3(.216,.372,.38),vec3(.916,.683,.422),pow(l,11.));
 return mix(fog,vec3(.68,.79,.91),.6*season.y+.19*frost.x);
}
vec3 haze(vec3 c,vec3 p){
 vec3 ray=p-cameraPosition;
 float d=length(ray);
 vec3 dir=ray/d;
 float fade=1.-exp(-(.022+.012*frost.x)*d-.000152*d*d);
 vec3 air=fogColour(dir)*(.82+.21*smoothstep(-.12,.38,dir.y));
 return mix(c,air,fade);
}
`
// The same seed, elevation and stem centre are used at both detail levels.
// Complementary coverage masks hide the silhouette change over a wide band.
const transition=`
uniform vec3 player;
float noiseAtPixel(){
 return fract(52.982*fract(dot(gl_FragCoord.xy,vec2(.06711,.005837))));
}
float blendRange(vec3 p){
 return smoothstep(${mobile?'16.,25.':'27.,40.'},length(p.xz-player.xz));
}`
function farForest(scene,world,U){
 const material=new T.ShaderMaterial({uniforms:U,side:T.DoubleSide,
  vertexShader:`
   attribute vec3 info;
   varying vec3 pos,data;
   varying vec2 tex;
   void main(){
    pos=position;data=info;tex=uv;
    gl_Position=projectionMatrix*viewMatrix*vec4(pos,1.);
   }`,
  fragmentShader:`
   uniform sampler2D leaves,botany;
   uniform vec4 denFrame;
   uniform float digging;
   varying vec3 pos,data;
   varying vec2 tex;
   ${transition}
   ${lightCode}
   void main(){
    float d=length(pos.xz-player.xz);
    float cover=1.-smoothstep(${mobile?'68.,88.':'94.,120.'},d);
    float pixel=noiseAtPixel();
    if(pixel>=cover)discard;
    vec3 col;
    if(data.x<.5){
     // The low-resolution horizon must not fill the excavated hollow.
     if(digging>0.&&d<16.&&distance(pos.xz,denFrame.xy)<4.35)discard;
     col=mix(vec3(.172,.201,.107),vec3(.069,.18,.203),data.z);
    }else{
     if(pixel>=blendRange(pos))discard;
     col=mix(vec3(.17,.135,.108),vec3(.45,.43,.365),data.z);
     if(data.x>1.5){
      vec4 twig=texture2D(botany,vec2(.5*data.z,.5)+.007+tex*.486,-.68);
      if(twig.a<.32)discard;
      col=twig.rgb*vec3(.39,.58,.77)+vec3(.022,.035,.023);
     }
    }
    col=mix(col,vec3(.74,.82,.87),season.y*(data.x<.5?.96:data.x>1.5?.48:.12));
    gl_FragColor=vec4(haze(col*data.y,pos),1.);
   }`})
 const tiles=new Map(),queue=[],limit=mobile?6:8
 let lastX=Infinity,lastZ=Infinity
 function make(i,j){
  const b=new Batch(),up=V(0,1,0)
  const {trees,ground}=world.patch(i,j,true)
  for(let u=0;u<=8;u++)for(let v=0;v<=8;v++){
   const x=i*span+u*2,z=j*span+v*2,d=bankDistance(x,z),k=b.next
   const y=d<0?water:ground(x,z)
   b.add(V(x,y-.23,z),up,0,0,0,1,d<0?1:0)
   if(u&&v)b.quad(k-10,k-9,k-1,k)
  }
  for(const {x,y,z,h,width:r,birch,leanX,leanZ} of trees){
   if(world.broken.has(x+','+z))continue
   const rng=randomSeed(hash(floor(x*11),floor(z*11),842))
   const a=V(x,y-.46,z)
   const top=a.clone().add(V(leanX,h,leanZ))
   const k=b.next
   for(let q=0;q<5;q++){
    let f=TAU*q/5,c=cos(f),s=sin(f)
    b.add(a.clone().add(V(c*r,0,s*r)),up,0,0,1,.75,Number(birch))
    b.add(top.clone().add(V(c*.036,0,s*.036)),up,0,1,1,1.3,Number(birch))
    const m=k+q*2,n=k+(q+1)%5*2
    b.quad(m,m+1,n,n+1)
   }
   for(let j=0;j<24;j++){
    const t=.23+j*.031,f=j*2.4+x,w=(.62+rng()*.49)*Math.pow(h/14,.56)*(1.04-t)*4.73
    const o=a.clone().lerp(top,t),q=b.next
    for(let v=0;v<=1;v++)for(const side of [-1,1]){
     const dir=V(cos(f)*v-sin(f)*side*.69,(-.61+.37*rng())*v+.32*side,sin(f)*v+cos(f)*side*.69)
     b.add(o.clone().addScaledVector(dir,w),up,(side+1)*.5,v,2,.75+.42*t,Number(birch))
    }
    b.quad(q,q+1,q+2,q+3)
   }
  }
  const mesh=new T.Mesh(b.build(),material)
  mesh.renderOrder=-1
  scene.add(mesh);tiles.set(i+','+j,{i,j,mesh})
 }
 function update(i,j,now){
  if(i!==lastX||j!==lastZ){
   lastX=i;lastZ=j
   for(const [key,t] of tiles)if(max(abs(t.i-i),abs(t.j-j))>limit){
    scene.remove(t.mesh);t.mesh.geometry.dispose();tiles.delete(key)
   }
   queue.length=0
   for(let u=-limit;u<=limit;u++)for(let v=-limit;v<=limit;v++){
    if(hypot(u,v)>limit+1||tiles.has((i+u)+','+(j+v)))continue
    queue.push([i+u,j+v])
   }
   const dist=([a,b])=>hypot(a-i,b-j)
   queue.sort((a,b)=>dist(b)-dist(a))
  }
  let budget=now?400:3
  while(queue.length&&budget-->0)make(...queue.pop())
 }
 update.removeStem=f=>{
  const i=floor(f.x/span),j=floor(f.z/span),old=tiles.get(i+','+j)
  if(old){scene.remove(old.mesh);old.mesh.geometry.dispose();make(i,j)}
 }
 return update
}
const fragment=`
${transition}
uniform sampler2D wood,moss,leaves,trunkMap,matMap,shadowDepth,botany,velvet,riverbed;
uniform vec3 paws[4];
uniform float mirrored,time,planning,surge;
uniform vec4 burn;
varying vec3 cut;
uniform mat4 lightVP,localBear;
varying vec3 worldPos,N,meta;
varying vec2 tex;
${lightCode}
vec3 tile(vec2 coords,vec2 offset){
 vec2 uv=offset+.006+.488*abs(fract(coords*.5)*2.-1.);
 return textureGrad(wood,uv,dFdx(coords)*.488,dFdy(coords)*.488).rgb;
}
float shadeBear(vec3 p){
 vec3 q=(lightVP*vec4(p,1.)).xyz*.5+.5;
 if(max(abs(q.x-.5),abs(q.y-.5))>.48)return 0.;
 float v=0.;
 for(int i=0;i<7;i++){
  float a=2.4*float(i);
  vec2 uv=q.xy+.003*sqrt(float(i))*vec2(cos(a),sin(a));
  v+=smoothstep(.001,.023,q.z-texture2D(shadowDepth,uv).r);
 }
 return v/7.;
}
void main(){
 if(noiseAtPixel()<blendRange(worldPos))discard;
 if(mirrored>.5&&worldPos.y<.476+surge)discard;
 if(planning>.5&&worldPos.y>player.y+2.35&&distance(worldPos.xz,player.xz)<(planning>1.5?38.:10.))discard;
 vec3 p=worldPos,n=normalize(N);
 float id=floor(meta.x+.5),ao=meta.y;
 vec3 colour;
 #ifdef GREEN
 if(id>5.5&&id!=13.&&id!=14.&&cut.x+cut.y>.12)discard;
 if(id==13.||id==14.||id==4.||id==5.){
  // Let nearby boughs frame the view without obscuring the player.
  vec3 focus=player+vec3(0.,.86,0.);
  vec3 arm=focus-cameraPosition;
  float t=clamp(dot(p-cameraPosition,arm)/max(.001,dot(arm,arm)),0.,1.);
  float gap=length(cameraPosition+arm*t-p);
  if(gap<mix(.69,1.32,t)||length(cameraPosition-p)<.96)discard;
 }
 if(id>=13.){
  vec2 offset=vec2(mod(id-13.,2.),id<15.?1.:0.)*.5;
  vec4 leaf=texture2D(botany,offset+.006+tex*.488,-.49);
  float mask=min(tex.x,1.-tex.x);
  float edge=smoothstep(.001,.069,mask)*(1.-smoothstep(.955,1.,tex.y));
  if(leaf.a*edge<.37)discard;
  colour=leaf.rgb*mix(1.37,1.,smoothstep(.38,.93,leaf.a));
  if(id<15.)colour*=vec3(.52,.77,.94)*(.71+.38*tex.y);
  if(id==15.)colour*=mix(vec3(.59,.53,.42),vec3(.99,.88,.57),meta.z);
  if(id==16.){
   colour*=vec3(.77,.86,.54)*(.62+.57*tex.y);
   n=normalize(n+vec3(0.,1.4,0.));
  }
 }else if(id>11.5){
  colour=mix(vec3(.132,.244,.092),vec3(.46,.51,.182),smoothstep(.0,.68,meta.z));
  colour=mix(colour,vec3(.67,.239,.062),smoothstep(.72,1.,meta.z));
  colour*=.85+.22*tex.y+.19*exp(-abs(tex.x)*68.);
 }else if(id>10.5){
  colour=mix(vec3(.297,.363,.153),vec3(.66,.492,.21),meta.z)*(.82+.61*tex.y);
 }else{
 vec2 offset=vec2(mod(id,2.),id<5.5?1.:0.)*.5;
 vec3 leaf=texture2D(leaves,offset+.002+tex*.496,-.74).rgb;
 if(max(max(leaf.r,leaf.g),leaf.b)<.114)discard;
 // Reduce dark fringes from averaging thin needles in distant mip levels.
 colour=leaf*(.96+.32*tex.y)*mix(1.53,1.,smoothstep(.11,.38,leaf.g));
 if(id==4.)colour*=vec3(.74,.91,.89);
 if(id==5.)colour*=vec3(.99,.88,.72);
 if(id==6.)colour*=mix(vec3(.94,1.04,.81),vec3(2.07,.91,.37),smoothstep(.28,.92,meta.z));
 if(id==7.)colour=colour*mix(vec3(.94,1.08,.75),vec3(1.25,1.04,.74),meta.z)+vec3(.114,.129,.048)*(.61+tex.y);
 }
 #else
 if(id==2.){
  vec2 xy=p.xz;
  vec3 soil=tile(xy*.38,vec2(0.));
  vec3 carpet=texture2D(velvet,xy*.93+p.yy*.23).rgb;
  vec3 mat=texture2D(moss,xy*.31).rgb;
  float f=texture2D(moss,xy*.118+.32).r;
  float path=1.-smoothstep(.04,1.08,meta.z+1.23*(f-.23)+.14*sin(4.1*xy.y+.7*xy.x));
  float swale=sin(.94*xy.x+.48*xy.y)+sin(xy.y*1.76-.86*xy.x);
  float cushion=smoothstep(.03,1.09,.39*swale+2.55*(f-.13));
  vec3 litter=texture2D(matMap,xy*.62).rgb;
  vec3 worn=mix(litter,soil*vec3(1.09,1.04,.92),.17+.55*path);
  vec3 plush=mix(mat,carpet*vec3(.95,.94,.71),.58+.33*cushion);
  plush*=vec3(.89,1.,.88)+vec3(.22,.12,.028)*cushion;
  colour=mix(plush,worn,.092+.29*(1.-cushion)+.57*path);
  colour*=mix(vec3(.91,.97,.94),vec3(1.19,1.08,.72),smoothstep(-.52,1.42,swale));
  colour*=.85+.52*f+.053*swale;
  colour*=mix(vec3(.78,.89,.87),vec3(1.18,1.06,.88),smoothstep(.71,.99,n.y));
  vec3 pebbles=texture2D(riverbed,xy*.69).rgb;
  float caustic=.5+.5*cos(24.*xy.x+3.*sin(4.7*xy.y+time)+2.*cos(6.*xy.x-time));
  pebbles*=.94+.34*pow(caustic,5.)*smoothstep(.0,.26,.48-p.y);
  colour*=.78+.22*smoothstep(.03,.37,p.y-.48);
  colour=mix(mix(soil,pebbles,.86)*(.93+.12*smoothstep(-.16,1.2,tex.x)),colour,smoothstep(.22,1.83,tex.x+.75*f));
 }else if(id==17.){
  vec3 pile=texture2D(velvet,p.xz*.93+p.yy*.23).rgb;
  vec3 base=texture2D(moss,p.xz*.31).rgb;
  colour=mix(base,pile,.78)*mix(vec3(.79,.94,.71),vec3(1.08,1.05,.82),.5+.5*sin(meta.z));
  colour*=.98+.24*tex.y;
 }else if(id==10.){
  colour=mix(vec3(.30,.145,.054),vec3(.84,.515,.156),meta.z)*(.87+.16*abs(tex.x));
  colour*=1.-.24*exp(-abs(tex.y)*45.);
 }else if(id==1.){
  vec3 w=pow(abs(n),vec3(5.));w/=max(.001,w.x+w.y+w.z);
  vec2 q=vec2(.5,.5);
  vec3 rock=tile(p.zy*.55,q)*w.x+tile(p.xz*.55,q)*w.y+tile(p.xy*.55,q)*w.z;
  vec3 lichen=texture2D(velvet,p.xz*.97+p.yy*.42).rgb*vec3(.83,.88,.68);
  colour=mix(rock*vec3(.79,.81,.82),lichen,smoothstep(.19,1.04,n.y+lichen.g*.94)*.91);
 }else if(id==8.){
  float ring=length(tex-.5);
  colour=vec3(.57,.376,.205)*(.84+.13*sin(ring*173.+sin(tex.x*26.)));
  if(ring>.436)colour*=.46;
 }else{
  vec3 bark=texture2D(trunkMap,tex).rgb*(.9+.32*texture2D(moss,p.xz*.24+p.yy*.18).r);
  float colony=texture2D(moss,tex*1.16).r;
  float crust=smoothstep(.21,.41,colony*.74+bark.g*.38);
  bark=mix(bark*vec3(.52,.594,.587),bark*vec3(.93,1.31,1.24),crust);
  if(id==9.)bark=mix(bark,vec3(.49,.53,.45),smoothstep(.15,.43,bark.g)*.55);
  colour=mix(bark,texture2D(velvet,tex*1.45).rgb*vec3(.73,.81,.62),smoothstep(.39,1.,meta.z+colony*.74)*.97);
 }
 float height=dot(colour,vec3(.28,.61,.11));
 vec3 slope=cross(dFdy(p),n)*dFdx(height)+cross(n,dFdx(p))*dFdy(height);
 n=normalize(n-.79*slope/(length(dFdx(p))+length(dFdy(p))+.00001));
 #endif
 #ifdef GREEN
 if(id==15.||id==5.||id==12.)colour=mix(colour,vec3(.32,.54,.146)*(.51+colour.g),season.z+season.w*.84);
 if(id==12.||id==15.)colour=mix(colour,colour*vec3(1.38,.68,.43),season.x*.5);
 #else
 if(id==2.||id==17.)colour*=1.+vec3(-.065,.19,.04)*season.z+vec3(-.12,.12,-.03)*season.w;
 #endif
 if(id==2.||id==17.||id==10.){
  float bare=smoothstep(.015,.39,cut.x+cut.y);
  if(bare>0.){
   vec3 earth=texture2D(matMap,p.xz*.87+p.yy*.28).rgb*vec3(.86,.64,.42);
   colour=mix(colour,earth,bare);
   ao*=1.-.91*cut.z*smoothstep(.15,.83,cut.x);
   n=normalize(mix(n,normalize(cross(dFdx(p),dFdy(p))),bare*.68));
  }
 }
 float snowOnGround=0.;
 float snowMask=smoothstep(.04,.69,n.y+colour.g*.62-.23);
 #ifdef GREEN
 snowMask=max(snowMask,.68*smoothstep(.38,1.,tex.y+.15)*smoothstep(.045,.27,colour.g));
 #endif
 if(id==17.)snowMask*=.85+.15*smoothstep(.04,.31,colour.g);
 if(season.y>.001){
  float wind=.5+.24*sin(.91*p.x+.54*p.z)+.16*sin(p.z*2.31-p.x*1.6);
  float crystals=texture2D(velvet,p.xz*1.73+.61*p.yy).g;
  float deposit=season.y+.29*(wind-.5)+.42*(crystals-.26);
  float coat=smoothstep(.02,.81,deposit)*smoothstep(0.,.16,season.y);
  vec3 powder=vec3(.754,.848,.926)*(.88+.21*crystals+.13*colour.g);
  if(id==2.||id==17.){
   // Static, ragged edges grow together. Only the snow level changes with time.
   float flecks=texture2D(moss,p.xz*.87).r;
   float accumulation=snowpack-(id==17.?tex.x:tex.y);
   float margin=accumulation+.36*(crystals-.26)+.27*(flecks-.22);
   float land=id==17.?1.:max(smoothstep(0.,.92,tex.x),smoothstep(.515,.72,p.y));
   coat=land*smoothstep(0.,.12,snowpack)*(.18*smoothstep(-.17,.03,margin)+.82*smoothstep(-.055,.065,margin));
   float deep=smoothstep(.02,.53,accumulation);
   snowMask=mix(snowMask,1.,deep*.94);
   powder=vec3(.697,.751,.827)*(.78+.36*crystals+.21*flecks+.05*wind);
   snowOnGround=snowMask*coat*(1.-cut.z*cut.x);
   ao=mix(ao,sqrt(max(ao,0.)),coat*deep*.68);
  }
  colour=mix(colour,powder,snowMask*coat*(1.-cut.z*cut.x));
 }
 float sun=.5*visibility(p+n*.025)+.25*visibility(p+n*.025+vec3(.053,0.,.035))+.25*visibility(p+n*.025-vec3(.053,0.,.035));
 // Soften the low winter sun on powder. Sample across the narrow shafts
 // cast through the crowns and limit clipping in the bright snow.
 if(snowOnGround>.01){
  vec3 q=p+n*.025;
  float soft=0.;
  float angle=6.283*noiseAtPixel();
  vec2 tap=vec2(cos(angle),sin(angle));
  for(int j=0;j<6;j++){
   soft+=visibility(q+vec3(tap.x,0.,tap.y)*(.046+.039*float(j)));
   tap=mat2(-.7374,.6755,-.6755,-.7374)*tap;
  }
  sun=mix(sun,.1*sun+.15*soft,snowOnGround);
 }
 vec3 local=(localBear*vec4(p,1.)).xyz;
 if(dot(local.xz,local.xz)<9.&&local.y<1.6){
  sun*=1.-shadeBear(local);
  vec2 t=local.xz/vec2(1.01,.471);
  ao*=1.-.52*exp(-dot(t,t));
  for(int i=0;i<4;i++){
   vec2 dv=(local.xz-paws[i].xz)/vec2(.218,.131);
   ao*=1.-.88*exp(-dot(dv,dv)-paws[i].y*14.);
  }
 }
 float lit=max(dot(n,sunlight),0.);
 #ifdef GREEN
 lit=.31+.41*abs(dot(n,sunlight))+.58*pow(max(0.,dot(normalize(p-cameraPosition),sunlight)),5.);
 #endif
 vec3 sky=mix(vec3(.34,.32,.28),vec3(.916,1.025,1.04),.5+.5*n.y);
 sky=mix(sky,vec3(.905,.94,.995),snowOnGround*.8);
 sun*=1.-.56*snowOnGround;
 vec3 c=colour*ao*(sky+vec3(2.15,1.54,.795)*sun*(.19+lit)*(1.-.41*season.y));
 vec3 halfVector=normalize(sunlight+normalize(cameraPosition-p));
 float gloss=pow(max(0.,dot(n,halfVector)),22.);
 #ifdef GREEN
 if(id==11.||id==12.)c+=vec3(.04,.053,.019)+vec3(.119,.099,.042)*tex.y*tex.y;
 #endif
 float back=pow(max(0.,dot(normalize(p-cameraPosition),sunlight)),5.);
 float dew=pow(max(0.,dot(n,halfVector)),57.);
 c+=vec3(.213,.163,.099)*gloss*sun*ao;
 #ifdef GREEN
 if(id>=13.){
  float trans=smoothstep(.22,.95,tex.y);
  c+=vec3(1.,.62,.17)*back*sun*trans*(id<15.?.24:.51);
  if(id==16.)c+=vec3(.29,.181,.085)*sun*dew;
 }
 #else
 if(id==2.||id==1.||id==17.){
  float bounce=visibility(p+vec3(0.,1.16,0.))*.48+visibility(p+vec3(.31,.59,-.3))*.52;
  c+=vec3(1.,.69,.29)*sun*(.24*back+.59*dew)*ao;
  c+=colour*vec3(.65,.48,.21)*bounce*ao*(.33+.67*max(0.,n.y))*(1.-.69*snowOnGround);
 }
 #endif
 #ifdef GREEN
 c*=.93+.09*sin(.83*p.x+.54*p.z);
 #endif
 if(burn.w>0.){
  float d=distance(p.xz,burn.xy)-burn.w;
  float heat=(1.-smoothstep(-.4,4.2,d))*(1.-smoothstep(.0,7.,abs(p.y-burn.z)));
  float flicker=.84+.12*sin(12.*time+3.*p.x)+.08*sin(7.*time+p.z);
  c+=vec3(.69,.188,.025)*heat*flicker*(.6+.4*dot(n,normalize(vec3(burn.x,p.y+1.,burn.y)-p)));
 }
 gl_FragColor=vec4(haze(c,p),1.);
}`
// Geometry is grouped into spatial cells so branches behind the camera are culled.
class Batch{
 constructor(){this.pos=[];this.norm=[];this.uv=[];this.info=[];this.idx=[];this.stems=[]}
 add(p,n,u,v,id,ao=1,extra=0){
  this.pos.push(p.x,p.y,p.z);this.norm.push(n.x,n.y,n.z);this.uv.push(u,v);this.info.push(id,ao,extra)
 }
 quad(a,b,c,d){this.idx.push(a,b,c,c,b,d)}
 get next(){return this.pos.length/3}
 build(){
  let g=new T.BufferGeometry()
  for(let [name,a,k] of [['position',this.pos,3],['normal',this.norm,3],['uv',this.uv,2],['info',this.info,3]])g.setAttribute(name,new T.Float32BufferAttribute(a,k))
  g.setIndex(this.idx);g.computeBoundingSphere()
  return g
 }
}
function tapered(batch,a,b,r1,r2,id=0,n=9,cap=false,base=.81){
 const axis=b.clone().sub(a),len=axis.length();axis.normalize()
 let u=V(0,0,1).cross(axis)
 if(u.length()<.05)u=V(1,0,0).cross(axis)
 u.normalize()
 const v=axis.clone().cross(u)
 let k=batch.next
 for(let i=0;i<=n;i++){
  let angle=i*TAU/n,dir=u.clone().multiplyScalar(cos(angle)).addScaledVector(v,sin(angle))
  let irregular=1+.077*sin(5*angle+a.x)+.051*cos(3*angle+a.z)
  batch.add(a.clone().addScaledVector(dir,r1*irregular),dir,i/n*max(1,Math.round(r1*5)),0,id,base,id===0?.37:0)
  batch.add(b.clone().addScaledVector(dir,r2*irregular),dir,i/n*max(1,Math.round(r1*5)),len*.68,id,1,.01)
  if(i)batch.quad(k-2,k-1,k,k+1)
  k+=2
 }
 if(cap)for(const [center,r,sign] of [[a,r1,-1],[b,r2,1]]){
  const normal=axis.clone().multiplyScalar(sign),j=batch.next
  batch.add(center,normal,.5,.5,8)
  for(let i=0;i<=n;i++){
   let f=i*TAU/n
   batch.add(center.clone().addScaledVector(u,r*cos(f)).addScaledVector(v,r*sin(f)),normal,.5+.5*cos(f),.5+.5*sin(f),8)
   if(i)batch.idx.push(j,j+i,j+i+1)
  }
 }
}
// A leaf spray bends along a branch rather than rotating to face the viewer.
function spray(batch,a,angle,width,reach,rise,bow,bank,id,tint,extra=0){
 const steps=id===6||id===15?4:id===7||id===16?1:2
 const dx=cos(angle),dz=sin(angle),k=batch.next
 for(let j=0;j<=steps;j++){
  const t=j/steps,lift=rise*t+bow*t*(1-t)*4
  const n=V(-dx*rise,dz*bank+reach,-dz*rise).normalize()
  for(const side of [-1,1]){
   let w=side*.5*width
   let pt=V(a.x+dx*reach*t-dz*w*cos(bank),a.y+lift+w*sin(bank),a.z+dz*reach*t+dx*w*cos(bank))
   batch.add(pt,n,(side+1)*.5,t,id,tint*(.61+.39*t),extra)
  }
  if(j)batch.quad(k+j*2-2,k+j*2-1,k+j*2,k+j*2+1)
 }
}
function boulder(b,r){
 const n=r.r<.2?6:mobile?14:22,m=r.r<.2?3:8
 const base=b.next,eps=.026*r.r
 for(let j=0;j<=m;j++)for(let i=0;i<=n;i++){
  const t=j/m,angle=i/n*TAU
  const w=(1+.046*cos(angle*3+r.x*3.1)+.034*sin(angle*5-r.z))*(1-t**1.26)*r.r
  const x=r.x+w*cos(angle),z=r.z+w*sin(angle)
  const p=V(x,rockHeight(r,x,z),z)
  let norm=V(rockHeight(r,x-eps,z)-rockHeight(r,x+eps,z),2*eps,
   rockHeight(r,x,z-eps)-rockHeight(r,x,z+eps)).normalize()
  b.add(p,norm,0,0,1,.57+.43*smooth(0,.54,t))
  let ii=base+j*(n+1)+i
  if(j&&i)b.quad(ii-n-2,ii-n-1,ii-1,ii)
 }
}
function spruce(b,trunk,id,r,h,seed){
 const n=mobile?10:r>.29?20:12,repeat=max(1,Math.round(r*4))
 const thin=r<=thinRadius
 const levels=thin?[0,.24,.49,.93,.93,1.26,1.67,2.18,2.75,...Array.from({length:Math.ceil(h-2.75)},(_,i)=>min(h,3.75+i))]:[0,.24,.49,.93,1.67,h*.31,h*.56,h*.81,h]
 let start=b.next
 for(let row=0;row<levels.length;row++){
  const y=levels[row],joint=thin&&(row===3||row===4)
  if(thin&&row===4)start=b.next
  const center=trunk(y/h),t=y/h
  for(let i=0;i<=n;i++){
   let f=i/n*TAU,lobe=.5+.5*cos(f*5+seed+.24*sin(y*1.6))
   let flare=(.15+.64*lobe*lobe)*Math.exp(-y*2)
   let w=r*(1.027-.94*t*t+flare+.053*cos(3*f-seed)+.024*sin(f*7+y))
   let normal=V(cos(f),flare*.89+.03,sin(f)).normalize()
   let p=center.clone().add(V(cos(f)*w,0,sin(f)*w))
   if(joint)p.y+=r*(.39*sin(7*f+seed)+.26*cos(5*f))
   const wet=1-smooth(.2,1.37+.52*sin(f*4+seed),y)
   let k=b.next
   b.add(p,normal,repeat*i/n+.021*sin(y*1.58)+seed,y*.432+seed,id,.58+.42*smooth(.08,1.17,y),wet)
   if(i&&y&&!(thin&&row===4)){
    const prev=k-n-2-(thin&&row===5?n+2:0)
    b.quad(prev,prev+1,k-1,k)
   }
  }
  if(joint){
   // Matching torn edges with exposed heartwood on both halves.
   const normal=V(0,row===3?1:-1,0),k=b.next
   b.add(center,normal,.5,.5,8)
   for(let i=0;i<=n;i++){
    const idx=(k-n-1+i)*3,f=i/n*TAU
    b.add(V(...b.pos.slice(idx,idx+3)),normal,.5+.48*cos(f),.5+.48*sin(f),8)
    if(i)b.idx.push(k,k+i,k+i+1)
   }
  }
 }
 return start
}
// A raised midrib and two curled halves catch the low grazing light.
function litter(b,ground,x,z,r,a,tint){
 const dx=r*cos(a),dz=r*sin(a),k=b.next
 for(const [u,v,h] of [[-1,0,.09],[-.27,-.55,.18],[-.04,0,.03],[-.27,.55,.13],[.52,-.37,.15],[.52,.37,.09],[1,0,.27]]){
  const X=x+dx*u-dz*v,Z=z+dz*u+dx*v
  b.add(V(X,ground(X,Z)+.007+r*h,Z),V(v*dz/r,1,-v*dx/r).normalize(),u,v,10,.89,tint)
 }
 for(let i of [0,1,2,0,2,3,1,4,2,3,2,5,4,6,2,2,6,5])b.idx.push(k+i)
}
// Curved ribbons break up grass clumps, especially in open meadows.
function sedge(b,a,angle,h,tint,colour){
 const dx=cos(angle),dz=sin(angle),k=b.next
 const width=.004+h*.013
 for(let j=0;j<3;j++){
  const t=j*.5,u=h*t*(.18+.79*t),w=width*(1-.98*t)
  const n=V(-dx*.73,.43+.57*t,-dz*.73).normalize()
  for(let side of [-1,1]){
   const pt=V(a.x+dx*u-dz*w*side,a.y+h*t*(1.38-.71*t),a.z+dz*u+dx*w*side)
   b.add(pt,n,(side+1)*.5,t,11,tint*(.61+.39*t),colour)
  }
  if(j)b.quad(k+2*j-2,k+2*j-1,k+2*j,k+2*j+1)
 }
}
// Whorls of folded oval leaves with a raised vein on each fine stem.
function bilberry(wood,b,p,rng,h,pigment){
 for(let j=0;j<5;j++){
  const a=j*2.39+pigment*3,len=h*(.66+.48*rng())
  const tip=p.clone().add(V(.65*len*cos(a),len,.65*len*sin(a)))
  tapered(wood,p,tip,.008,.002,0,3)
  for(let n=0;n<11;n++){
   const t=.23+.076*n,o=p.clone().lerp(tip,t)
   const f=a+n*2.4,dx=cos(f),dz=sin(f),k=b.next
   const size=(.059+.062*rng())*(1.34-.51*t)
   const slope=.6*rng()-.16
   const tint=clamp(pigment+.28*rng(),0,1)
   for(const [u,v] of [[0,0],[.45,-.29],[.48,0],[.45,.29],[1,0]]){
    const norm=V(-dx*slope-dz*v,1,-dz*slope+dx*v).normalize()
    const offset=V(dx*u-dz*v,slope*u+.14*sin(PI*u)-.21*abs(v),dz*u+dx*v)
    b.add(o.clone().addScaledVector(offset,size),norm,v,u,12,.54+.42*t,tint)
   }
   for(const idx of [0,1,2,0,2,3,1,4,2,2,4,3])b.idx.push(k+idx)
  }
 }
}
// Shape each needle fan around its spine. Both wings hang below it,
// with a different roll and droop along the length of the bough.
function fan(b,o,angle,len,width,rise,roll,id,tint){
 const dx=cos(angle),dz=sin(angle),k=b.next
 const steps=mobile?2:3
 for(let j=0;j<=steps;j++){
  const t=j/steps,lift=rise*t-len*.074*sin(PI*t),curl=.17*sin(angle+4*t)
  for(let side=-1;side<=1;side++){
   const fold=side*(roll+curl)-abs(side)*.53
   const x=len*t-.047*len*abs(side)*sin(t*PI),w=side*width*.5
   const pt=V(o.x+dx*x-dz*w*cos(fold),o.y+lift+width*.5*sin(fold),o.z+dz*x+dx*w*cos(fold))
   const n=V(-dx*rise/len-dz*side*.57,.76,-dz*rise/len+dx*side*.57).normalize()
   b.add(pt,n,.5+.5*side,t,id,tint*(.61+.39*t))
   const i=k+j*3+side+1
   if(j&&side>-1)b.quad(i-4,i-3,i-1,i)
  }
 }
}
function crown(wood,foliage,trunk,r,h,x,z){
 const rand=randomSeed(hash(floor(x*35),floor(z*35),164))
 const low=max(2.92/h,.175+.183*rand())
 const levels=mobile?8:10
 for(let j=0;j<levels;j++){
  const q=j/levels,t=low+(.97-low)*q
  const spread=(.74+.34*rand())*min(3.35,h*.23)*(1-.83*q**1.45)
  const count=j===0?3:4+floor(2*rand())
  for(let branch=0;branch<count;branch++){
   const angle=branch*TAU/count+j*2.39+rand()*.63
   const o=trunk(t+rand()*.039)
   const len=spread*(.59+.54*rand())
   const rise=max(2.24+trunk(0).y-o.y,len*(-.46+.33*q+rand()*.25))
   const dx=cos(angle),dz=sin(angle)
   const stem=u=>o.clone().add(V(dx*len*u,rise*u-.074*len*sin(PI*u),dz*len*u))
   const tone=.79+.37*rand()
   if(j<5&&branch%2===0){
    const mid=stem(.46)
    tapered(wood,o,mid,r*.105,.024,0,4)
    tapered(wood,mid,stem(.92),.024,.006,0,3)
   }
   fan(foliage,stem(.1),angle,len*.99,len*(.54+.32*rand()),rise*.96,rand()*.71-.36,rand()<.4?14:13,tone)
   if(len>1.13&&j<6){
    for(let n=0;n<(mobile?2:4);n++){
     const side=n%2?1:-1,u=.23+n*.15
     const extension=len*(.26+rand()*.2)*(1-.46*u)
     fan(foliage,stem(u),angle+side*(.42+.59*rand()),extension,extension*.84,
      -extension*(.49+.72*rand()),side*(.32+rand()*.56),14,tone)
    }
   }
  }
 }
}
// Low irregular cushions share the terrain's world-space moss texture.
// The skirts follow the height field so that no rim floats over a slope.
function cushion(b,ground,snowLine,x,z,r,seed,tint){
 const k=b.next,steps=mobile?8:12
 const h=min(.072,r*.235)
 b.add(V(x,ground(x,z)+h,z),V(0,1,0),snowLine(x,z),1,17,tint,seed)
 for(let i=0;i<steps;i++){
  const a=i/steps*TAU+seed,dx=cos(a),dz=sin(a)
  const width=r*(1.17+.16*sin(3*a+seed)+.08*cos(5*a))
  for(let j=0;j<3;j++){
   const q=[.36,.71,1][j],u=x+dx*q*width,v=z+dz*q*width*.87
   const y=ground(u,v)+h*(1-q*q)**2-.006*q
   const slope=4*h*q*(1-q*q)/width
   b.add(V(u,y,v),V(dx*slope,1,dz*slope).normalize(),snowLine(u,v),1-q,17,tint*(1-.095*q),seed)
  }
  const m=k+i*3+1,n=k+((i+1)%steps)*3+1
  b.idx.push(k,n,m);b.quad(m,m+1,n,n+1);b.quad(m+1,m+2,n+1,n+2)
 }
}
function vegetation(world,emit,snowLine){
 const rng=randomSeed(hash(world.i,world.j,909)),{ground}=world,X=world.i*span,Z=world.j*span
 const batches=new Map()
 const group=(x,z,green=false)=>{
  const id=Number(green)
  if(!batches.has(id))batches.set(id,{b:new Batch(),green})
  return batches.get(id).b
 }
 for(const tree of world.trees){
  const {x,y,z,h,width:r,birch,leanX,leanZ}=tree
  const wood=group(x,z),foliage=group(x,z,true)
  const id=birch?9:0,a=V(x,y-.23,z),lean=V(leanX,0,leanZ)
  const trunk=t=>a.clone().add(V(0,h*t,0)).addScaledVector(lean,t*t)
  const woodStart=spruce(wood,trunk,id,r,h,x*.731),leafStart=foliage.next
  if(!birch)crown(wood,foliage,trunk,r,h,x,z)
  const low=birch?.25:.31
  const count=birch?32:0
  for(let j=0;j<count;j++){
   let t=mix(low,.994,j/count),angle=j*2.39+sin(2*x)+rng()*.7
   let start=trunk(t)
   let len=(birch?2.45:3.1)*(.48+rng()*.52)*(.21+.79*(1-(t-low)/(1-low))**.61)*(h/14)**.54
   let rise=birch?len*(.5+.46*rng()):len*(-.36+.56*rng()+.29*t)
   if(j%3===0)tapered(wood,start,start.clone().add(V(cos(angle)*len*.84,rise*.89,sin(angle)*len*.84)),r*.147,.014,id,4)
   spray(foliage,start,angle,len*(.78+rng()*.47),len*1.17,rise,-len*.106,rng()*.86-.43,birch?5:4,.64+rng()*.46)
  }
  for(let j=0;j<6;j++){
   let t=.13+low*rng()*.62,angle=j*1.26+rng()
   let a=trunk(t),length=r*(1.2+1.6*rng())
   const b=a.clone().add(V(cos(angle)*length,-.42*length,sin(angle)*length))
   tapered(wood,a,b,r*.085,.009,id,4)
   if(!birch&&j%3===0)fan(foliage,b,angle,.59,.46,-.31,.37,14,.82)
  }
  if(r<=thinRadius){
   wood.stems.push({tree,start:woodStart,end:wood.next})
   foliage.stems.push({tree,start:leafStart,end:foliage.next})
  }
 }
 for(const {a,b} of world.roots){
  tapered(group(a.x,a.z),V(a.x,a.y,a.z),V(b.x,b.y,b.z),a.r,b.r,0,6,false,.78)
 }
 for(const r of world.rocks)boulder(group(r.x,r.z),r)
 for(const o of world.logs){
  let a=V(o.x-o.half*o.dx,o.y1+o.r*.83,o.z-o.half*o.dz)
  let b=V(o.x+o.half*o.dx,o.y2+o.r*.83,o.z+o.half*o.dz)
  let wood=group(o.x,o.z)
  tapered(wood,a,b,o.r,o.r*.94,0,15,true,.88)
  for(let i=0;i<5;i++){
   const p=a.clone().lerp(b,.09+i*.18),d=(i%2?1:-1)*(.35+rng()*.23)
   tapered(wood,p,p.clone().add(V(o.dx*.26+o.dz*d,-.013+rng()*.12,o.dz*.26-o.dx*d)),o.r*.28,.018,0,5,true)
  }
 }
 for(let i=0;i<(mobile?282:548);i++){
  let x=X+rng()*span,z=Z+rng()*span,road=abs(z-trail(x))
  const bank=bankDistance(x,z),open=meadow(x,z)
  if(bank<.18||road<.58+rng()*.66)continue
  let h=(.137+.384*rng()**2)*(.75+.58*rng()),a=V(x,ground(x,z)-.024,z),seed=rng()
  const b=group(x,z,true),tint=.78+.37*rng()
  if(seed<.22*(1-open)){
   for(let j=0;j<6;j++)spray(b,a,j*1.047+rng()*.47,h*.69,h*(.45+.73*rng()),h*(.29+rng()),h*.36,.2*rng()-.1,6,tint)
  }else if(seed<.279*(1-open)&&road>2.7){
   const species=rng()>.57?5:4
   for(let j=0;j<9;j++)spray(b,a,j*2.4,h*2,h*(.6+rng()),h*(1.22+rng()*2.2),h*.2,.36*rng(),species,tint)
  }else{
   const angle=rng()*PI
   const colour=open*.53+rng()*.41
   if(seed>.58){
    for(let j=0;j<2;j++)spray(b,a,angle+j*1.571,h*1.03,.04,h*.78,0,0,7,tint,colour)
   }else{
    for(let j=0;j<(mobile?4:8);j++){
     const dir=angle+j*2.39
     const X=x+cos(dir)*.062,Z=z+sin(dir)*.062
     sedge(b,V(X,ground(X,Z)-.009,Z),dir,h*(.35+.48*rng()),tint,colour)
    }
   }
  }
 }
 // Clusters on both sides of the trail, thinning in the worn centre.
 const shrub=randomSeed(hash(world.i,world.j,249))
 for(let i=0;i<(mobile?8:18);i++){
  const x=X+span*shrub(),z=Z+span*shrub(),shade=shrub()**2
  if(bankDistance(x,z)<.24||abs(z-trail(x))<1.04)continue
  for(let v=0;v<3;v++){
   let u=x+shrub()-.5,w=z+shrub()-.5
   bilberry(group(u,w),group(u,w,true),V(u,ground(u,w)-.024,w),shrub,.15+.31*shrub(),shade)
  }
 }
 const scatter=randomSeed(hash(world.i,world.j,8302))
 for(let i=0;i<(mobile?37:80);i++){
  let cx=X+scatter()*span,cz=Z+scatter()*span
  if(bankDistance(cx,cz)<-.12)continue
  for(let j=0;j<7;j++){
   const x=cx+scatter()*1.7-.85,z=cz+scatter()*1.7-.85
   const b=group(x,z),y=ground(x,z),road=abs(z-trail(x))
   let f=scatter()*TAU,r=.038+scatter()*.061
   if(j===0&&i%3===0){
    const X=x+cos(f)*.32,Z=z+sin(f)*.32
    tapered(b,V(x,y+.008,z),V(X,ground(X,Z)+.012,Z),.015,.005,0,4)
   }else if(j===1&&i%2===0)boulder(b,{x,y,z,r,h:r*.41})
   else if(j===2&&road>.69){
    const green=group(x,z,true),autumn=scatter(),size=.28+.44*scatter()
    for(let k=0;k<8;k++)spray(green,V(x,y-.018,z),f+k*2.39,size*.51,size*(.58+scatter()*.64),size*(.15+.51*scatter()),size*.39,.55*scatter()-.275,autumn>.29?15:6,.77+.24*scatter(),autumn)
   }else litter(b,ground,x,z,r,f,scatter())
  }
 }
 const velvet=randomSeed(hash(world.i,world.j,6309))
 const mat=group(X,Z)
 for(let i=0;i<(mobile?143:252);i++){
  const cx=X+velvet()*span,cz=Z+velvet()*span
  if(bankDistance(cx,cz)<.54||abs(cz-trail(cx))<.45+velvet()*.55)continue
  const size=.087+.273*velvet()**1.4,light=.91+.24*velvet()
  for(let j=0;j<3;j++){
   const x=cx+size*(velvet()-.5)*2,z=cz+size*(velvet()-.5)*2
   const radius=size*(.57+.56*velvet())
   cushion(mat,ground,snowLine,x,z,radius,6.28*velvet(),light)
   if(j===0&&!mobile){
    const clump=group(x,z,true)
    for(let n=0;n<9;n++){
     const a=n*2.39+cx
     const u=x+radius*.53*cos(a),v=z+radius*.53*sin(a)
     const base=ground(u,v)+min(.072,radius*.235)*.62
     const height=.019+.041*abs(sin(a*5))
     const k=clump.next,normal=V(.25*cos(a),.84,.25*sin(a))
     for(const side of [-1,1])clump.add(V(u+.006*side*sin(a),base,v-.006*side*cos(a)),normal,0,0,11,.81,.39)
     clump.add(V(u+.025*cos(a),base+height,v+.025*sin(a)),normal,0,1,11,1.28,.78)
     clump.idx.push(k,k+1,k+2)
    }
   }
  }
 }
 for(const tree of world.trees){
  for(let i=0;i<14;i++){
   const f=i*2.39+tree.z,d=tree.width*(1.15+velvet()*1.23)
   cushion(mat,ground,snowLine,tree.x+d*cos(f),tree.z+d*sin(f),tree.width*(.54+.51*velvet()),f,.82+.24*velvet())
  }
 }
 for(const {b,green} of batches.values())emit(b,green)
}

function terrain(world,tile,emit){
 const {step,N,ground,near}=world,b=new Batch(),stream=new Batch()
 let shoreline=false
 const thresholds=new Float32Array(N*N)
 const sx=tile.i*span,sz=tile.j*span
 for(let v=0;v<N;v++)for(let u=0;u<N;u++){
  const x=sx+u*step,z=sz+v*step,y=ground(x,z)
  const n=V(ground(x-step,z)-ground(x+step,z),step*2,ground(x,z-step)-ground(x,z+step)).normalize()
  let shade=1
  for(const ob of near(x,z))shade=min(shade,.37+.63*smooth(-.21,.86,distance(ob,x,z)))
  let k=b.next,d=bankDistance(x,z)
  shade*=1-clamp((ground(x-.25,z)+ground(x+.25,z)+ground(x,z-.25)+ground(x,z+.25)-4*y)*1.61,0,.33)
  b.add(V(x,y,z),n,d,world.snowLine(x,z),2,shade,abs(z-trail(x)))
  if(u&&v)b.quad(k-N-1,k-1,k-N,k)
  thresholds[k]=d<2?freezePoint(x,z,d):0
  if(d<3.4){
   shoreline=true
   if(u&&v&&y<water+.69){
    const l=stream.next
    for(const [a,c,index] of [[x-step,z-step,k-N-1],[x-step,z,k-1],[x,z-step,k-N],[x,z,k]]){
     const f=pool(riverIndex(a,c),Math.round((c-4)/82))
     const flow=(riverX(riverIndex(a,c),c+.1)-riverX(riverIndex(a,c),c-.1))*5
     stream.add(V(a,water,c),n,a-f.lip,c-f.z,thresholds[index],flow,abs(channel(a,c)))
    }
    stream.quad(l,l+1,l+2,l+3)
   }
  }
 }
 emit(b,false,true)
 if(stream.idx.length)emit(stream,false,false,true)
 if(!shoreline)return
 const rand=randomSeed(hash(tile.i,tile.j,961)),stone=new Batch(),rush=new Batch()
 for(let i=0;i<620;i++){
  const x=sx+rand()*span,z=sz+rand()*span,d=bankDistance(x,z)
  if(d>1.41||d< -1.05)continue
  const y=ground(x,z)
  if(d>0&&i%4===0){
   const h=.19+.37*rand()
   for(let j=0;j<13;j++)sedge(rush,V(x+rand()*.16,y-.024,z+rand()*.16),j*2.39,h*(.45+.68*rand()),.92,.1+.42*rand())
  }else{
   const r=.022+.156*rand()**3
   boulder(stone,{x,y:y-.009,z,r,h:r*(.29+rand()*.35)})
  }
 }
 if(stone.idx.length)emit(stone,false)
 if(rush.idx.length)emit(rush,true)
}
function riverMaterial(U){
 return new T.ShaderMaterial({uniforms:U,side:T.DoubleSide,depthWrite:true,
  vertexShader:`
  varying vec2 basin,flow;
  varying float edge;
  uniform vec2 frost;
  varying vec3 pos;
  varying vec4 projected;
  attribute vec3 info;
  uniform mat4 mirrorVP;
  uniform float time;
  ${waterGLSL}
  void main(){
   pos=position;basin=uv;flow=info.yz;
   edge=frost.y>0.?frost.y-info.x:-1.;
   float seal=smoothstep(-${iceBand},${iceBand},edge);
   pos.y=mix(riverLevel(pos.xz,time),${iceTop},seal);
   projected=mirrorVP*vec4(pos,1.);
   gl_Position=projectionMatrix*viewMatrix*vec4(pos,1.);
  }`,
  fragmentShader:`
  varying float edge;
  uniform mat4 localBear;
  uniform vec3 paws[4];
  uniform vec4 herd[7];
  varying vec2 basin,flow;
  varying vec3 pos;
  varying vec4 projected;
  uniform sampler2D mirrorMap,bedColour,bedDepth;
  uniform vec2 screenSize,planes;
  uniform vec3 player;
  uniform float time,surge;
  uniform vec4 ripples[10];
  ${lightCode}
  float hash21(vec2 p){
   vec3 q=fract(p.xyx*.1031);q+=dot(q,q.yzx+33.33);return fract((q.x+q.y)*q.z);
  }
  float noise2(vec2 p){
   vec2 i=floor(p),u=fract(p);u=u*u*(3.-2.*u);
   return mix(mix(hash21(i),hash21(i+vec2(1.,0.)),u.x),mix(hash21(i+vec2(0.,1.)),hash21(i+1.),u.x),u.y);
  }
  float linearZ(float d){return planes.x*planes.y/(planes.y*(1.-d)+planes.x*d);}
  void main(){
   vec2 screen=gl_FragCoord.xy/screenSize;
   vec2 x=pos.xz;
   vec3 eye=normalize(cameraPosition-pos);
   float viewZ=linearZ(gl_FragCoord.z);
   float depth=max(0.,linearZ(texture2D(bedDepth,screen).r)-viewZ);
   vec2 chute=vec2(basin.x+1.23,basin.y*.59);
   float crash=length(chute);
   vec2 current=normalize(vec2(flow.x,1.))*(1.-.84*smoothstep(3.,7.,flow.y));
   current=mix(current,normalize(chute-vec2(.02,0.))*1.55,1.-smoothstep(.2,5.6,crash));
   vec2 uv=x-current*time*.21;
   float a=dot(x,vec2(2.4,4.6))-time*3.2;
   float b=dot(x,vec2(-4.6,2.2))-time*2.7;
   vec2 slope=.009*cos(a)*vec2(2.4,4.6)+.006*cos(b)*vec2(-4.6,2.2);
   float t1=mod(time,4.),t2=mod(time+2.,4.);
   vec2 p1=x-current*t1*.54,p2=x-current*t2*.54;
   float k=abs(t1*.5-1.);
   vec2 wave=mix(vec2(noise2(p1*6.),noise2(p1*10.)),vec2(noise2(p2*6.),noise2(p2*10.)),k);
   slope+=(wave-.5)*vec2(.119,.086)*(1.+2.*surge);
   float rings=0.;
   for(int i=0;i<10;i++){
    vec4 r=ripples[i];
    float age=time-r.z;
    if(age<0.||age>1.75||r.w<.01)continue;
    vec2 delta=x-r.xy-current*.22*age;
    float d=length(delta),q=d-1.08*age;
    float amp=exp(-q*q*11.-age*1.52)*r.w;
    slope+=normalize(delta+.0001)*amp*.185*sin(q*26.);
    rings+=amp*smoothstep(.71,.99,cos(q*26.));
   }
   float turbulence=1.-smoothstep(.38,2.93,crash);
   slope+=normalize(chute+.0001)*turbulence*.169*sin(crash*16.-time*9.+wave.x*2.);
   vec3 n=normalize(vec3(-slope.x,1.,-slope.y));
   vec2 bend=(mat3(viewMatrix)*vec3(slope.x,0.,slope.y)).xy;
   vec2 refraction=screen+bend*.091*smoothstep(0.,.39,depth);
   float dist=linearZ(texture2D(bedDepth,refraction).r)-viewZ;
   if(dist<0.){refraction=screen;dist=depth;}
   vec3 bed=texture2D(bedColour,refraction).rgb;
   vec3 litPoint=pos+vec3(0.,.063,0.);
   float sun=.25*(visibility(litPoint)+visibility(litPoint+vec3(.039,0.,.024))
              +visibility(litPoint+vec3(-.055,0.,.033))+visibility(litPoint+vec3(.011,0.,-.052)));
   float fresnel=.117+.82*pow(1.-clamp(dot(n,eye),0.,1.),4.);
   vec2 mirror=projected.xy/projected.w*.5+.5;
   vec3 reflection=texture2D(mirrorMap,clamp(mirror+vec2(bend.x,-bend.y)*.129,.002,.998)).rgb;
   vec3 atten=exp(-min(dist,12.)*vec3(1.29,.56,.41));
   vec3 inscatter=vec3(.059,.245,.238)*(.81+.52*sun+.13*wave.x);
   inscatter=mix(inscatter,vec3(.27,.204,.113)*(.7+.4*sun),surge*1.72);
   vec3 c=mix(mix(inscatter,bed,atten),reflection,fresnel);
   float spark=pow(max(0.,dot(reflect(-sunlight,n),eye)),249.);
   c+=vec3(1.,.839,.551)*spark*(.22+sun*1.84);
   float streak=mix(noise2(p1*4.1),noise2(p2*4.1),k);
   float froth=surge*streak*.88+turbulence*(.58+.83*streak)+rings*.59+.35*(1.-smoothstep(.0,.088,depth))*wave.y;
   float bubbles=mix(noise2(p1*21.),noise2(p2*21.),k);
   float foam=smoothstep(.52,1.13,froth*.84+.33*wave.y+.34*(bubbles-.42));
   c=mix(c,vec3(.81,.914,.865)*(.75+.22*sun),foam);
   // Frozen plates stay in world space while the current moves underneath.
   if(edge>-.08){
    float grain=noise2(x*37.);
    float drift=noise2(x*.83)*.6+noise2(x*3.13)*.27+grain*.13;
    float rim=edge+.025*(noise2(x*9.)-.5)+.011*(grain-.5);
    float seal=smoothstep(-${iceBand},${iceBand},rim);
    vec2 frostUV=x*.77+vec2(.17*drift,.16*noise2(x*2.7));
    vec2 cell=floor(frostUV),st=fract(frostUV),best=vec2(8.);
    for(int u=-1;u<=1;u++)for(int v=-1;v<=1;v++){
     vec2 id=vec2(float(u),float(v));
     vec2 delta=id-st+.13+.74*vec2(hash21(cell+id),hash21(cell+id+37.5));
     float w=dot(delta,delta);
     best=vec2(min(best.x,w),min(best.y,max(best.x,w)));
    }
    float split=sqrt(best.y)-sqrt(best.x);
    float vein=(1.-smoothstep(.0,.017,split))*(.2+.8*noise2(x*1.35));
    float white=smoothstep(.03,.34,rim)*smoothstep(.43,.88,drift+.25*season.y);
    float banks=1.-smoothstep(.0,.065,abs(rim-.014));
    vec3 pane=mix(vec3(.135,.302,.35),vec3(.46,.656,.719),.17+.59*drift);
    vec3 iceRef=texture2D(mirrorMap,clamp(mirror+(vec2(grain,drift)-.5)*.003,.002,.998)).rgb;
    float shine=.13+.39*pow(1.-clamp(eye.y,0.,1.),3.);
    vec3 glaze=mix(pane,iceRef,shine);
    glaze+=vec3(.5,.71,.83)*(.52*vein+.35*banks*grain+.1*grain);
    glaze=mix(glaze,vec3(.81,.88,.92)*(.92+.13*grain),white*.86);
    glaze*=.85+.28*sun;
    vec3 local=(localBear*vec4(pos,1.)).xyz;
    vec2 shadow=local.xz/vec2(1.,.51);
    float contact=.52*exp(-dot(shadow,shadow));
    if(dot(local.xz,local.xz)<3.){
     for(int i=0;i<4;i++){
      vec2 foot=(local.xz-paws[i].xz)/vec2(.23,.16);
      contact=max(contact,.93*exp(-dot(foot,foot)-14.*max(0.,paws[i].y)));
     }
    }
    for(int i=0;i<7;i++){
     vec4 h=herd[i];
     if(h.z==0.&&h.w==0.)continue;
     vec2 v=x-h.xy;
     vec2 q=vec2(dot(v,h.zw),dot(v,vec2(-h.w,h.z)))/vec2(.96,.43);
     contact=max(contact,.72*exp(-dot(q,q)));
    }
    glaze*=1.-contact;
    c=mix(c,glaze,seal);
   }
   gl_FragColor=vec4(mix(texture2D(bedColour,screen).rgb,haze(c,pos),smoothstep(.0,.054,depth)),1.);
  }`})
}
function sky(scene,U){
 const dome=new T.Mesh(new T.SphereGeometry(151,40,22),new T.ShaderMaterial({
  uniforms:U,side:T.BackSide,depthWrite:false,
  vertexShader:`varying vec3 ray;
  void main(){
   ray=position;
   gl_Position=projectionMatrix*viewMatrix*vec4(cameraPosition+position,1.);
  }`,
  fragmentShader:`varying vec3 ray;
  ${lightCode}
  void main(){
   vec3 d=normalize(ray);
   float sun=max(0.,dot(d,sunlight));
   vec3 c=mix(fogColour(d),vec3(.39,.568,.67),smoothstep(.0,.73,d.y));
   float disc=smoothstep(.999847,.999896,sun);
   c+=vec3(1.,.702,.318)*(.39*pow(sun,52.)+.69*pow(sun,1200.));
   c=mix(c,vec3(1.,.998,.908),disc);
   gl_FragColor=vec4(c,1.);
  }`
 }))
 dome.frustumCulled=false;dome.renderOrder=-5;scene.add(dome)
}
function motes(scene,U){
 const rand=randomSeed(199),dust=new T.BufferGeometry()
 dust.setAttribute('position',new T.Float32BufferAttribute(Array.from({length:2250},()=>rand()*17-8.5),3))
 const specks=new T.Points(dust,new T.ShaderMaterial({
  uniforms:U,transparent:true,depthWrite:false,blending:T.AdditiveBlending,
  vertexShader:`
   uniform float time;
   uniform vec3 player;
   uniform vec2 frost;
   uniform vec4 season;
   varying float opacity;
   void main(){
    vec3 p=position;
    p.y+=.21*sin(time*.55+p.x*11.);
    p.x+=.22*time;
    p=player+mod(p-player+8.5,17.)-8.5;
    gl_Position=projectionMatrix*viewMatrix*vec4(p,1.);
    gl_PointSize=clamp(11./gl_Position.w,1.,9.);
    opacity=(1.-min(1.,season.y+1.98*frost.x))*(.27+.2*sin(time*1.84+position.z*3.))*(1.-smoothstep(4.,8.,length(p-player)));
   }`,
  fragmentShader:`varying float opacity;void main(){gl_FragColor=vec4(1.,.84,.49,opacity*(1.-smoothstep(.01,.5,length(gl_PointCoord-.5))));}`
 }))
 specks.frustumCulled=false;scene.add(specks)
 const debris=new T.BufferGeometry()
 debris.setAttribute('position',new T.Float32BufferAttribute(Array.from({length:132},()=>rand()*2-1),3))
 const particles=new T.Points(debris,new T.ShaderMaterial({
  uniforms:U,transparent:true,depthWrite:false,
  vertexShader:`uniform float burst;
   uniform vec3 impact;
   varying float opacity;
   void main(){
    vec3 p=impact+position*vec3(.93,1.3,.91)*burst;
    p.y+=burst*1.22-4.1*burst*burst;
    gl_Position=projectionMatrix*viewMatrix*vec4(p,1.);
    gl_PointSize=clamp(32./gl_Position.w,1.,15.);
    opacity=max(0.,.75-burst)*step(.001,burst);
   }`,
  fragmentShader:`varying float opacity;void main(){gl_FragColor=vec4(.73,.55,.31,opacity*(1.-smoothstep(.0,.5,length(gl_PointCoord-.5))));}`
 }))
 particles.frustumCulled=false;scene.add(particles)
}
// Save rest positions only for the touched stem. The colour, reflection
// and shadow passes share this geometry, including the moving crown.
function deformStem(parts,f,ground){
 if(!parts)return
 for(const part of parts){
  const {geo,start,end,tree}=part
  const p=geo.attributes.position,n=geo.attributes.normal
  if(!part.rest){
   part.rest=p.array.slice(start*3,end*3)
   part.norm=n.array.slice(start*3,end*3)
  }
  const {x,y,z,leanX,leanZ,h}=tree
  const {dx,dz,settle}=f
  const base=y+splitHeight
  const update=(attr)=>{
   attr.addUpdateRange(start*3,(end-start)*3)
   attr.needsUpdate=true
  }
  if(!f.bend&&!f.turn){
   p.array.set(part.rest,start*3);n.array.set(part.norm,start*3)
  }else for(let i=start,j=0;i<end;i++,j+=3){
   const H=part.rest[j+1]-base
   const curve=stemAt(f,H)
   const s=sin(curve.angle),c=cos(curve.angle)
   const unlean=settle*((H+.93)/h)**2
   const u=part.rest[j]-x-leanX*unlean,v=part.rest[j+2]-z-leanZ*unlean
   const radial=u*dx+v*dz
   const offset=curve.along+(c-1)*radial+settle*.48
   let py=base+curve.up-s*radial
   if(settle){
    const l=H+.48,r=tree.width*(1-.94*unlean)
    const bed=ground(x+dx*l,z+dz*l)
    py+=settle*(bed+.83*r-base)
    // Compress the lower branches against the soil.
    py=mix(py,max(py,bed-.026),settle)
   }
   p.setXYZ(i,x+u+dx*offset,py,z+v+dz*offset)
   const A=part.norm[j],B=part.norm[j+1],C=part.norm[j+2],rad=A*dx+C*dz
   const d=(c-1)*rad+s*B
   n.setXYZ(i,A+dx*d,c*B-s*rad,C+dz*d)
  }
  update(p);update(n)
  if(f.done||(!f.bend&&!f.turn)){
   part.rest=part.norm=null
   geo.computeBoundingSphere()
  }
 }
}
// The same module runs in the terrain worker, including in the offline blob
// build. Only transfer typed arrays. Three objects stay on the render thread.
if(typeof WorkerGlobalScope!=='undefined'&&self instanceof WorkerGlobalScope){
 const map=buildWorld()
 self.onmessage=({data})=>{
  const {i,j,coarse}=data
  mobile=coarse
  map.prune(i,j)
  const tile=map.patch(i,j),parts=[],buffers=[]
  function collect(batch,green,land=false,wet=false){
   const geo=batch.build(),attrs={}
   for(const [name,a] of Object.entries(geo.attributes)){
    attrs[name]=a.array;buffers.push(a.array.buffer)
   }
   const index=geo.index.array
   buffers.push(index.buffer)
   const {center,radius}=geo.boundingSphere
   parts.push({attrs,index,center,radius,stems:batch.stems,green,land,wet})
  }
  terrain(map,tile,collect)
  vegetation(tile,collect,map.snowLine)
  self.postMessage({i,j,parts},buffers)
 }
}
function unpack(part){
 const geo=new T.BufferGeometry()
 for(const [key,a] of Object.entries(part.attrs))geo.setAttribute(key,new T.BufferAttribute(a,key==='uv'?2:3))
 geo.setIndex(new T.BufferAttribute(part.index,1))
 geo.boundingSphere=new T.Sphere(V().copy(part.center),part.radius)
 return geo
}
export async function forest(scene,world,renderer,origin={x:0,y:0,z:0}){
 const loader=new T.TextureLoader()
 const [wood,moss,leaves,bark,carpet,botany,velvet,riverbed]=await Promise.all(['wood','moss','foliage','bark','carpet','botany','velvet','riverbed'].map(x=>loader.loadAsync('./'+x+'.webp')))
 scene.userData.shelterMaps={velvet,bark,carpet}
 moss.wrapS=moss.wrapT=velvet.wrapS=velvet.wrapT=riverbed.wrapS=riverbed.wrapT=T.MirroredRepeatWrapping
 bark.wrapS=bark.wrapT=carpet.wrapS=carpet.wrapT=T.RepeatWrapping
 for(const map of [wood,moss,leaves,bark,carpet,botany,velvet,riverbed])map.anisotropy=min(8,renderer.capabilities.getMaxAnisotropy())
 const res=min(mobile?2048:4096,renderer.capabilities.maxTextureSize)
 const depth=new T.DepthTexture(res,res,T.UnsignedIntType)
 const target=new T.WebGLRenderTarget(res,res,{depthTexture:depth})
 const camera=new T.OrthographicCamera(-55,55,55,-55,.1,178)
 camera.position.copy(sunWorld).multiplyScalar(86);camera.lookAt(0,0,0);camera.updateMatrixWorld()
 canopyMap.grove.value=depth
 canopyMap.groveVP.value.multiplyMatrices(camera.projectionMatrix,camera.matrixWorldInverse)
 const herd=Array.from({length:7},()=>new T.Vector4(0,0,0,0))
 const U={...weather,surge:world.surge,burn:{value:new T.Vector4()},herd:{value:herd},planning:{value:0},denFrame:{value:new T.Vector4()},digging:{value:0},...shadowUniforms,...canopyMap,wood:{value:wood},trunkMap:{value:bark},riverbed:{value:riverbed},botany:{value:botany},velvet:{value:velvet},matMap:{value:carpet},moss:{value:moss},leaves:{value:leaves},
  sunlight:{value:sunWorld},
  time:{value:0},player:{value:V()},localBear:{value:new T.Matrix4()},paws:{value:contacts},impact:{value:V()},burst:{value:1}}
 scene.userData.digUniforms=U
 scene.userData.tracks=snowTracks(scene,world,U,vertex)
 const mirror=new T.WebGLRenderTarget(mobile?480:960,mobile?270:540)
 const reflection=new T.PerspectiveCamera(),clip=new T.Frustum(),vp=new T.Matrix4(),heading=V()
 Object.assign(U,{mirrorVP:{value:new T.Matrix4()},mirrorMap:{value:mirror.texture},mirrored:{value:0},wake:{value:new T.Vector2()}})
 const layer=new T.Scene()
 const ripples=Array.from({length:10},()=>new T.Vector4(0,0,-10,0))
 let index=0,stamp=-1
 scene.userData.ripple=(x,z,t,strength)=>{if(world.ice(x,z)<.38)ripples[index++%10].set(x,z,t,strength)}
 Object.assign(U,{bedColour:{value:null},bedDepth:{value:null},screenSize:{value:new T.Vector2()},planes:{value:new T.Vector2()},ripples:{value:ripples}})
 const river=riverMaterial(U)
 scene.userData.river={layer,U,active:false}
 const shadowScene=new T.Scene()
 const materials=[false,true].map(green=>{
  const defines=green?{GREEN:1}:{}
  return [
   new T.ShaderMaterial({uniforms:U,defines,vertexShader:vertex,fragmentShader:fragment,side:T.DoubleSide}),
   new T.ShaderMaterial({uniforms:{time:U.time,snowpack:U.snowpack,leaves:U.leaves,botany:U.botany,player:U.player,denFrame:U.denFrame,digging:U.digging},defines,vertexShader:vertex,side:T.DoubleSide,
    fragmentShader:`uniform sampler2D leaves,botany;
    varying vec2 tex;
    varying vec3 meta;
    void main(){
     #ifdef GREEN
     float id=floor(meta.x+.5);
     if(id>=13.){
      if(id==16.)discard;
      vec2 offset=vec2(mod(id-13.,2.),id<15.?1.:0.)*.5;
      if(texture2D(botany,offset+.006+tex*.488).a<.53)discard;
     }else if(id<10.5){
      vec2 offset=vec2(mod(id,2.),id<5.5?1.:0.)*.5;
      if(texture2D(leaves,offset+.002+tex*.496).g<.158)discard;
     }
     #endif
     gl_FragColor=vec4(1.);
    }`})
  ]
 })
 const horizon=farForest(scene,world,U)
 const tiles=new Map(),pending=[],stems=new Map()
 let lastFlex=null,lastShadow=-1,shadowSnow=0,dirty=false
 let ci=Infinity,cj=Infinity,shadowX=Infinity,shadowZ=Infinity
 const radius=mobile?2:3
 let worker=null,inflight=null,finished=null
 if(typeof Worker!=='undefined'){
  try{
   worker=new Worker(import.meta.url,{type:'module'})
   worker.onmessage=e=>{finished=e.data}
   worker.onerror=()=>{
    worker.terminate();worker=null
    if(inflight)pending.push(inflight)
    inflight=null
   }
  }catch{worker=null}
 }
 function add(i,j,parts){
  const objects=[]
  function emit(batch,green,land=false,wet=false){
   const geo=parts?unpack(batch):batch.build(),[mat,cast]=materials[Number(green)]
   for(const part of batch.stems){
    const key=part.tree.x+','+part.tree.z
    if(!stems.has(key))stems.set(key,[])
    const entry={...part,geo}
    stems.get(key).push(entry)
    const broken=world.broken.get(key)
    if(broken)deformStem([entry],broken,world.ground)
   }
   const obj=new T.Mesh(geo,wet?river:mat)
   obj.renderOrder=land?-3:green?1:-2
   if(wet)layer.add(obj);else scene.add(obj)
   let shadow=null
   if(!wet){
    shadow=new T.Mesh(geo,cast)
    shadowScene.add(shadow)
   }
   objects.push({obj,shadow,wet,parts:batch.stems})
   batch.pos=batch.norm=batch.info=batch.idx=batch.uv=null
  }
  if(parts){
   for(const part of parts)emit(part,part.green,part.land,part.wet)
  }else{
   const tile=world.patch(i,j)
   terrain(world,tile,emit)
   vegetation(tile,emit,world.snowLine)
  }
  tiles.set(i+','+j,{i,j,objects})
 }
 function stream(p,initial=false){
  const i=floor(p.x/span),j=floor(p.z/span)
  // A small margin avoids churn when paw placement straddles a cell edge.
  if((i!==ci||j!==cj)&&(abs(p.x-(ci+.5)*span)>span*.5+1||abs(p.z-(cj+.5)*span)>span*.5+1)){
   ci=i;cj=j
   for(const [key,t] of tiles)if(max(abs(t.i-i),abs(t.j-j))>radius){
    for(const {obj,shadow,parts} of t.objects){
     for(const {tree} of parts)stems.delete(tree.x+','+tree.z)
     obj.removeFromParent()
     if(shadow)shadowScene.remove(shadow)
     obj.geometry.dispose()
    }
    tiles.delete(key)
   }
   world.prune(i,j)
   pending.length=0
   for(let a=i-radius;a<=i+radius;a++)for(let b=j-radius;b<=j+radius;b++){
    if(!tiles.has(a+','+b))pending.push([a,b])
   }
   const dist=([a,b])=>hypot((a+.5)*span-p.x,(b+.5)*span-p.z)
   pending.sort((a,b)=>dist(b)-dist(a))
  }
  horizon(ci,cj,initial)
  if(finished){
   const {i:a,j:b,parts}=finished
   if(max(abs(a-ci),abs(b-cj))<=radius&&!tiles.has(a+','+b))add(a,b,parts)
   finished=inflight=null
   if(!pending.length)dirty=true
  }
  // Synchronously fill only the immediate view. The distant canopy stays
  // visible while the next rings are generated, one outstanding tile at a time.
  let budget=initial?(worker?16:100):worker?0:1
  while(pending.length&&budget-->0)add(...pending.pop())
  if(worker&&!inflight)while(pending.length){
   const next=pending.pop()
   if(tiles.has(next.join(',')))continue
   inflight=next
   worker.postMessage({i:next[0],j:next[1],coarse:mobile})
   break
  }
  const flex=p.climb?.flex
  if(flex||lastFlex){
   const f=flex||lastFlex
   if(!flex&&!f.cracked)f.bend=0
   if(f.cracked&&!f.removed){horizon.removeStem(f);f.removed=true}
   deformStem(stems.get(f.x+','+f.z),f,world.ground)
   if(!flex||p.clock-lastShadow>(mobile?.24:.12)){dirty=true;lastShadow=p.clock}
  }
  lastFlex=flex||null
  if(abs(shadowSnow-U.snowpack.value)>.15)dirty=true
  if(initial||dirty||hypot(shadowX-p.x,shadowZ-p.z)>9&&!pending.length){
   dirty=false
   // Reuse the static canopy map between light camera updates.
   shadowX=p.x;shadowZ=p.z;shadowSnow=U.snowpack.value
   const center=V(p.x,p.y,p.z)
   camera.position.copy(center).addScaledVector(sunWorld,86)
   camera.lookAt(center);camera.updateMatrixWorld()
   canopyMap.groveVP.value.multiplyMatrices(camera.projectionMatrix,camera.matrixWorldInverse)
   renderer.setRenderTarget(target);renderer.render(shadowScene,camera);renderer.setRenderTarget(null)
  }
 }
 stream(origin,true)
 const ambient=new T.HemisphereLight(0xfff6ea,0x806856,1.37)
 const light=new T.DirectionalLight(0xffdda3,2.1);light.position.copy(sunWorld)
 const fill=new T.DirectionalLight(0xfffcf8,.92);fill.position.set(1,2,4)
 scene.add(ambient,light,fill)
 sky(scene,U);motes(scene,U)
 return (p,body,cam,planning=false)=>{
  U.planning.value=Number(planning)
  U.player.value.copy(body.position)
  U.localBear.value.copy(body.matrixWorld).invert()
  U.time.value=p.clock;U.burst.value=(1-p.impact)*.746
  if(p.impact>0)U.impact.value.set(p.hitX,p.hitY,p.hitZ)
  const split=p.climb?.flex
  if(split?.cracked){
   U.impact.value.set(split.x,split.y+splitHeight,split.z)
   U.burst.value=split.time
  }
  stream(p)
  cam.updateMatrixWorld()
  clip.setFromProjectionMatrix(vp.multiplyMatrices(cam.projectionMatrix,cam.matrixWorldInverse))
  const surfaces=[]
  let reflect=false
  for(const tile of tiles.values())for(const {obj,wet} of tile.objects){
   const sphere=obj.geometry.boundingSphere
   obj.visible=sphere.center.distanceTo(cam.position)<sphere.radius+(mobile?32:47)
   if(wet&&obj.visible){
    surfaces.push(obj)
    if(clip.intersectsSphere(sphere)&&sphere.center.distanceTo(cam.position)<sphere.radius+28)reflect=true
   }
  }
  scene.userData.river.active=reflect
  if(p.clock>stamp+.15&&p.gait>.1&&bankDistance(p.x,p.z)<3.4){
   stamp=p.clock
   for(const foot of contacts){
    const v=V(foot.x,foot.y,foot.z).applyMatrix4(body.matrixWorld)
    if(v.y<waterY(v.x,v.z,p.clock,U.surge.value)+.025&&world.ground(v.x,v.z)<water+U.surge.value+.02)
     scene.userData.ripple(v.x,v.z,p.clock,p.gait*.87)
   }
  }
  if(reflect){
   for(const obj of surfaces)obj.visible=false
   reflection.copy(cam)
   reflection.position.y=(water+U.surge.value)*2-cam.position.y
   cam.getWorldDirection(heading);heading.y*=-1
   reflection.up.set(0,1,0).applyQuaternion(cam.quaternion);reflection.up.y*=-1
   reflection.lookAt(heading.add(reflection.position));reflection.updateMatrixWorld()
   U.mirrorVP.value.multiplyMatrices(reflection.projectionMatrix,reflection.matrixWorldInverse)
   U.mirrored.value=1;body.visible=bankDistance(p.x,p.z)<7
   renderer.setRenderTarget(mirror);renderer.render(scene,reflection);renderer.setRenderTarget(null)
   U.mirrored.value=0;body.visible=true
   for(const obj of surfaces)obj.visible=true
  }
 }
}
