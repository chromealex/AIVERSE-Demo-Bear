// Distances in metres. +X is the bear's forward axis, +Z is its right.
const {sin,cos,hypot,exp,min,max,abs,floor}=Math
export const clamp=(n,l,h)=>max(l,min(n,h))
export const mix=(a,b,t)=>a+(b-a)*t
export const smooth=(a,b,t)=>{let u=clamp((t-a)/(b-a),0,1);return u*u*(3-2*u)}
export const damp=(a,b,k,dt)=>mix(a,b,1-exp(-k*dt))
export function randomSeed(seed){
 return ()=>((seed=(Math.imul(seed,1664525)+1013904223)>>>0)/4294967296)
}
export const trail=x=>2.9*sin(.17*x)-1.4*sin(.32*x)+1.2*sin(x*.073)
export const span=16,step=.25,N=65,water=.48
// World-space noise. Each patch can be evicted and reconstructed independently.
export function hash(i,j,s=0){
 let h=Math.imul(i,0x1f1f1f1f)^Math.imul(j,0x6593a3b5)^s
 h=Math.imul(h^(h>>>16),0x7feb352d)
 h=Math.imul(h^(h>>>15),0x846ca68b)
 return (h^(h>>>16))>>>0
}
function noise(x,z,seed){
 const i=floor(x),j=floor(z),a=smooth(0,1,x-i),b=smooth(0,1,z-j)
 return mix(mix(hash(i,j,seed),hash(i+1,j,seed),a),mix(hash(i,j+1,seed),hash(i+1,j+1,seed),a),b)/2147483648-1
}
// The same watershed drives terrain, waterfalls, wildlife and water contact.
export const riverX=(i,z)=>28+108*i+4.9*sin(z*.087)+2.5*sin(z*.177)+11*noise(i*3.1,z*.021,8729)
export const riverIndex=(x,z)=>Math.round((x-28-4.9*sin(z*.087)-2.5*sin(z*.177))/108)
export const channel=(x,z)=>x-riverX(riverIndex(x,z),z)
export function pool(i,j){
 const z=j*82+4, x=riverX(i,z)+2.1
 return {x,z,lip:x+5.88,id:i+','+j}
}
export function pond(i,j){
 return {x:68+i*108+5*sin(j*11),z:26+j*82+4*sin(5*i)}
}
export function bankDistance(x,z){
 const i=riverIndex(x,z)
 const stream=abs(x-riverX(i,z))-(3.14+1.09*sin(z*.145+x*.021)+.82*noise(x*.09,z*.13,177))
 const basin=pool(i,Math.round((z-4)/82))
 const lake=pond(Math.round((x-68)/108),Math.round((z-26)/82))
 const b=hypot(x-basin.x,(z-basin.z)*.89)-6.12
 const l=hypot(x-lake.x,.75*(z-lake.z))-8.2+1.28*noise(x*.17,z*.12,3009)
 const t=max(0,1.8-abs(stream-b))
 return min(l,min(stream,b)-t*t/7.2)
}
// The shore freezes first. A fast channel takes longer than still water and
// the waterfall keeps a turbulent patch open even at the coldest point.
export const iceTop=water+.034,iceBand=.059
export function freezePoint(x,z,d=bankDistance(x,z),axis=abs(channel(x,z))){
 const grain=.047*noise(x*.91,z*.91,399)+.018*noise(x*3.2,z*3.2,145)
 if(axis>15)return .115+.436*smooth(0,7.7,-d)+grain
 const f=pool(riverIndex(x,z),Math.round((z-4)/82))
 const plunge=hypot(x-f.lip+1.23,(z-f.z)*.59)
 const fast=1-smooth(.05,2.4,axis)
 const threshold=.195+.51*smooth(.0,4.35,-d)+.18*fast+grain
 return max(threshold,1.22*(1-smooth(1.43,4.68,plunge))+grain)
}
// Broad ripples are evaluated in world coordinates in both GPU passes.
export const waterGLSL=`
uniform float surge;
float riverLevel(vec2 x,float clockTime){
 return ${water}+surge+.009*sin(dot(x,vec2(2.4,4.6))-clockTime*3.2)
  +.006*sin(dot(x,vec2(-4.6,2.2))-clockTime*2.7)
  +.004*sin(dot(x,vec2(7.5,6.8))-clockTime*4.3);
}`
export function waterY(x,z,t,surge=0){
 return water+surge+.009*sin(x*2.4+z*4.6-t*3.2)+.006*sin(-4.6*x+2.2*z-t*2.7)+.004*sin(7.5*x+6.8*z-t*4.3)
}
export function meadow(x,z){
 const first=1-smooth(5,13,hypot(x-20,(z-1)*.84))
 const clearing=smooth(.04,.64,noise(x*.038,z*.038,623)+.31*noise(x*.11,z*.11,351))
 return max(first,clearing*smooth(8,21,hypot(x,z)),1-smooth(2,9,bankDistance(x,z)))
}
export function elevation(x,z){
 const off=abs(trail(x)-z),w=smooth(1,8,off)
 const hill=.83*sin(.119*x+.07*z)+.61*cos(.183*z-.086*x)-.32*cos(.41*x+.17*z)
 const ledges=w*(.46+.76*cos(.36*z+.19*x)+.51*sin(.23*x-.27*z))
 const ground=.082*sin(1.64*x+.82*z)*cos(z*.92)+.024*sin(3.12*x-2.8*z)+.014*cos(5.2*z+.5*x)
 const h=hill+ledges+ground*(.52+.76*w)
 const range=4.2+5.9*noise(.021*x,.021*z,673)+1.85*noise(.043*x,.043*z,330)+h*.62
 const high=mix(h,max(1.23+h*.16,range),smooth(11,31,hypot(x,z)))
 const bank=bankDistance(x,z)
 const pocket=.21*smooth(.12,3.54,-bank)
 const shore=water-.45+.044*sin(x*2+z)+.96*smooth(-2.44,2.52,bank)+ground*.71-pocket
 // Low cushions and hollows, worn down on the trail and river banks.
 const cover=smooth(.19,1.58,off)*smooth(.24,2.1,bank)
 const moss=.144*noise(x*.91,z*.91,174)+.062*noise(x*2.15,z*2.15,327)+.028*noise(x*3.7,z*3.7,422)
 return mix(shore,high,smooth(1.6,22,bank))+(moss+.044)*cover
}
// Coordinates are in the bear's digging frame, with +X into the bank.
export function earthwork(x,z,t){
 const mouth=smooth(.44,1.51,x)*(1-smooth(2.56,3.55,x))*(1-smooth(.39,.98,abs(z)))
 const spoil=(1-smooth(.07,.55,abs(abs(z)-.94)))*(1-smooth(.26,1.2,abs(x-.64)))
 return t*(.27*spoil-1.11*mouth)
}
export function buildWorld(){
 let cold=0,snow=0
 const surge={value:0}
 const level=(x,z)=>water+(surge.value&&bankDistance(x,z)<3.4?surge.value:0)
 const flooded=(x,z)=>surge.value>0&&bankDistance(x,z)<3.4&&ground(x,z)<water+surge.value
 function setFrost(amount,pack=0){
  cold=clamp(amount,0,1)
  snow=clamp(pack,0,1)
 }
 function ice(x,z){
  if(!cold||ground(x,z)>iceTop)return 0
  const d=bankDistance(x,z)
  if(d>.68)return 0
  const edge=freezePoint(x,z,d)
  return smooth(edge-iceBand,edge+iceBand,cold)
 }
 // The bed stays immutable for fish, shoreline geometry and thawing.
 function footing(x,z){
  const y=ground(x,z)
  const level=cold&&y<iceTop?mix(y,iceTop,ice(x,z)):y
  if(!snow)return level
  // Match the displaced terrain. The ice and the submerged bed stay separate.
  const land=y>=.72?1:max(smooth(0,.92,bankDistance(x,z)),smooth(.515,.72,y))
  return level+.15*land*smooth(-.04,.91,snow-snowLine(x,z))
 }
 // Fixed deposition thresholds in world space. Keep the half-metre field
 // with its terrain tile so revisiting a place recreates the same drifts.
 function snowField(i,j){
  const line=new Float32Array(33*33)
  for(let di=-1;di<=1;di++)for(let dj=-1;dj<=1;dj++){
   for(const tree of patch(i+di,j+dj,true).trees){
    const u=(tree.x-i*span)*2,v=(tree.z-j*span)*2,r=2*(1+tree.width*2.7)
    for(let b=max(0,Math.ceil(v-r));b<=min(32,floor(v+r));b++)
     for(let a=max(0,Math.ceil(u-r));a<=min(32,floor(u+r));a++){
      const shade=(tree.birch?.14:.29)*(1-smooth(.16,1,hypot(a-u,b-v)/r))
      line[b*33+a]=max(line[b*33+a],shade)
     }
   }
  }
  for(let a=0;a<=32;a++)for(let b=0;b<=32;b++){
   const x=i*span+a*.5,z=j*span+b*.5,k=b*33+a
   const path=1-smooth(.1,1.26,abs(z-trail(x)))
   const wind=.29*noise(.51*x,.51*z,701)+.15*noise(1.37*x,1.37*z,702)+.08*noise(2.4*x,2.4*z,703)
   line[k]=clamp(.37+wind+.245*path+line[k],.06,.82)
  }
  return line
 }
 function snowLine(x,z){
  const i=floor(x/span),j=floor(z/span),tile=surface(i,j)
  const field=tile.snow??=snowField(i,j)
  const u=(x-i*span)*2,v=(z-j*span)*2,a=min(31,floor(u)),b=min(31,floor(v)),k=b*33+a
  return mix(mix(field[k],field[k+1],u-a),mix(field[k+33],field[k+34],u-a),v-b)
 }
 const layouts=new Map(),surfaces=new Map(),patches=new Map(),bins=new Map()
 const key=(i,j)=>i+','+j
 function surface(i,j){
  const k=key(i,j)
  if(surfaces.has(k))return surfaces.get(k)
  const heights=new Float32Array(N*N)
  for(let b=0;b<N;b++)for(let a=0;a<N;a++)heights[b*N+a]=elevation(i*span+a*step,j*span+b*step)
  // Evaluate tree seeds on either side of the border. Adjacent grids then
  // agree on the height of every vertex, including trees rooted across a seam.
  for(let di=-1;di<=1;di++)for(let dj=-1;dj<=1;dj++){
   for(const tree of patch(i+di,j+dj,true).trees){
    const u=(tree.x-i*span)/step,v=(tree.z-j*span)/step
    const radius=(.58+2.35*tree.width)/step
    for(let b=max(0,Math.ceil(v-radius));b<=min(64,floor(v+radius));b++)
     for(let a=max(0,Math.ceil(u-radius));a<=min(64,floor(u+radius));a++){
      const d=hypot(a-u,b-v)/radius
      const roll=.92+.13*sin(5*Math.atan2(b-v,a-u)+tree.z)
      heights[b*N+a]+=(.053+.61*tree.width)*(1-smooth(.09,1,d))*roll
     }
   }
  }
  // Interpolating cubic subdivision rounds off the 25 cm grid without
  // changing border vertices. Ghost samples make first derivatives agree.
  const fine=new Float32Array(129*129)
  const get=(a,b)=>a<0||b<0||a>64||b>64?elevation(i*span+a*.25,j*span+b*.25):heights[b*N+a]
  const row=(a,b)=>a%2?(.5625*(get((a-1)/2,b)+get((a+1)/2,b))-.0625*(get((a-3)/2,b)+get((a+3)/2,b))):get(a/2,b)
  for(let b=0;b<=128;b++)for(let a=0;a<=128;a++){
   const h=b%2?.5625*(row(a,(b-1)/2)+row(a,(b+1)/2))-.0625*(row(a,(b-3)/2)+row(a,(b+3)/2)):row(a,b/2)
   const x=i*span+a*.125,z=j*span+b*.125
   const moss=noise(x*2.73,z*2.73,73)*.041+.015*noise(x*5.17,z*5.17,721)
   fine[b*129+a]=h+moss*(.24+.76*smooth(.25,1.31,abs(z-trail(x))))
  }
  surfaces.set(k,{i,j,heights:fine})
  return surfaces.get(k)
 }
 // Same triangle split on the surface and under each paw.
 function ground(x,z){
  const i=floor(x/span),j=floor(z/span),{heights}=surface(i,j)
  const u=(x-i*span)*8,v=(z-j*span)*8,N=129
  const m=min(127,floor(u)),n=min(127,floor(v)),a=u-m,b=v-n,k=n*N+m
  return a+b<=1?heights[k]*(1-a-b)+heights[k+1]*a+heights[k+N]*b
   :heights[k+N+1]*(a+b-1)+heights[k+1]*(1-b)+heights[k+N]*(1-a)
 }
 function patch(i,j,far=false,sample=far?elevation:ground){
  const k=key(i,j)
  if(far&&layouts.has(k))return layouts.get(k)
  if(!far&&patches.has(k))return patches.get(k)
  const trees=[],rocks=[],logs=[],blocks=[],rng=randomSeed(hash(i,j,7385))
  const owns=(x,z)=>floor(x/span)===i&&floor(z/span)===j
  const add=ob=>{blocks.push(ob);return ob}
 function tree(x,z,r,h,birch=false){
  const t=add({type:'tree',x,z,r:r*1.14,y:sample(x,z),h,birch,width:r})
  const sway=randomSeed(hash(floor(x*11),floor(z*11),924))
  t.leanX=(sway()-.5)*h*.073
  t.leanZ=(sway()-.5)*h*.073
  trees.push(t)
 }
 function rock(x,z,r,h){
  rocks.push(add({type:'rock',x,z,r,y:sample(x,z),h}))
 }
 function log(x,z,angle,length,r){
  const dx=cos(angle),dz=sin(angle),half=length/2
  const y1=sample(x-half*dx,z-half*dz),y2=sample(x+half*dx,z+half*dz)
  logs.push(add({type:'log',x,z,r,dx,dz,half,y:min(y1,y2),h:abs(y2-y1)+r*2,y1,y2}))
 }
 const f=pool(riverIndex((i+.5)*span,(j+.5)*span),Math.round(((j+.5)*span-4)/82))
 for(let a=-4;a<=4;a++){
  const x=f.lip+1.08-.13*a*a,z=f.z+a*1.35
  if(owns(x,z))rock(x,z,1.34+.16*cos(a*3),3.7+.45*cos(a*1.94)-.123*a*a)
 }
 const specials=[
  [0,-2.6,-2.83,.5,16],[0,1.7,-2.24,.39,19],[0,4.6,3,.42,15],[0,2.4,3.8,.18,12,true],
  [0,11.6,-2.5,.43,19],[0,15,2.7,.25,13,true],
  [1,4.3,-1.34,.73,1.01],[1,3.86,-2.18,.55,.49],[1,8.7,4.7,1.23,1.85],[1,7.5,4.05,.63,.95],
  [2,6.1,.68,1.46,4.36,.282],[1,10.3,.04,1.18,1.06],[2,-5,-4.7,.37,4.8,.34]
 ]
 for(const [kind,x,z,...args] of specials)if(owns(x,z))[tree,rock,log][kind](x,z,...args)
 for(let a=0;a<5;a++)for(let b=0;b<5;b++){
  const x=i*span+3.2*(a+.21+.58*rng()),z=j*span+3.2*(b+.21+.58*rng())
  const open=meadow(x,z),bank=bankDistance(x,z),t=rng()
  if(x>-7&&x<15.9&&abs(z)<4.87||abs(z-trail(x))<1.53||bank<.79)continue
  if(t<.78*(1-open)){
   const r=.108+rng()**1.65*.424,birch=rng()<.21
   tree(x,z,birch?r*.66:r,6+r*16+rng()*6,birch)
  }else if(t>.885&&t<.98){
   const r=.28+rng()**2*1.08
   rock(x,z,r,r*(.58+rng()*.91))
  }else if(t>=.98&&open<.48&&abs(z-trail(x))>3)log(x,z,6.283*rng(),2+rng()*2.9,.18+rng()*.2)
 }
 if(far){
  const result={trees,ground:sample,i,j}
  layouts.set(k,result)
  return result
 }
 // Small exposed roots are walkable. Use the same tapered segments for
 // collision sampling and drawing, independent of decorative foliage.
 const roots=[]
 for(const tree of trees){
  if(tree.width<.22)continue
  tree.roots=[];const {x,z,width:r}=tree
  for(let i=0;i<5;i++){
   const a=i*2*Math.PI/5+rng(),span=r*(1.9+rng()*1.7)
   let last=null
   for(let j=0;j<=4;j++){
    const t=j/4,f=a+.08*sin(i+j),dx=x+cos(f)*span*t,dz=z+sin(f)*span*t
    const radius=mix(r*.435,.026,t)
    const point={x:dx,z:dz,y:ground(dx,dz)+radius*(.54-t*1.12),r:radius}
    if(last){
     const root={a:last,b:point}
     roots.push(root)
     tree.roots.push(root)
    }
    last=point
   }
  }
 }
  const tile={i,j,trees,rocks,logs,blocks,roots,ground}
  patches.set(k,tile)
  return tile
 }
 // Keep changes separate from the seeded terrain, including across tile eviction.
 const broken=new Map(),fallenBins=new Map()
 function breakTree(f,ob){
  f.stump={type:'stump',x:ob.x,z:ob.z,y:ob.y,r:ob.r,h:splitHeight}
  broken.set(key(ob.x,ob.z),f)
  bins.clear()
 }
 function landTree(f){
  const {x,z,dx,dz,width:r,h}=f
  const length=h-.23-splitHeight,half=length*.5
  const log=f.log={type:'log',x:x+dx*(half+.48),z:z+dz*(half+.48),dx,dz,half,r,
   y:ground(x,z),h:2*r,fallen:true,ground}
  // A fallen stem can cross a tile boundary. Index every nearby navigation bin.
  for(let i=floor((min(x,x+dx*length)-7)/4);i<=floor((max(x,x+dx*length)+7)/4);i++)
   for(let j=floor((min(z,z+dz*length)-7)/4);j<=floor((max(z,z+dz*length)+7)/4);j++){
    if(distance(log,i*4+2,j*4+2)>7.1)continue
    const k=key(i,j)
    if(!fallenBins.has(k))fallenBins.set(k,[])
    fallenBins.get(k).push(log)
   }
  bins.clear()
 }
 let den=null,structures=[],cliffs=[]
 function setCliffs(list){cliffs=list;bins.clear()}
 function setStructures(list){structures=list;bins.clear()}
 function setDen(site){
  den={x:site.x,y:site.y,z:site.z,site,type:'den',r:1.09,h:.91}
  bins.clear()
 }
 function near(x,z){
  const i=floor(x/4),j=floor(z/4),k=key(i,j)
  if(bins.has(k))return bins.get(k).list
  const list=[]
  for(let a=floor((4*i-6)/span);a<=floor((4*i+10)/span);a++)
   for(let b=floor((4*j-6)/span);b<=floor((4*j+10)/span);b++)
    for(const ob of patch(a,b).blocks){
     const extent=4.18+ob.r+(ob.half||0)
     if(abs(ob.x-i*4-2)<extent&&abs(ob.z-j*4-2)<extent){
      const f=ob.type==='tree'&&broken.get(key(ob.x,ob.z))
      list.push(f?f.stump:ob)
     }
    }
  if(fallenBins.has(k))list.push(...fallenBins.get(k))
  for(const block of cliffs)if(distance(block,i*4+2,j*4+2)<7.1)list.push(block)
  for(const block of structures)if(distance(block,i*4+2,j*4+2)<7.1)list.push(block)
  if(den&&abs(den.x-i*4-2)<7.8&&abs(den.z-j*4-2)<7.8)list.push(den)
  bins.set(k,{i,j,list})
  return list
 }
 function prune(i,j){
  for(const map of [surfaces,patches,bins,layouts]){
   const unit=map===bins?4:1
   for(const [key,t] of map)if(max(abs(t.i/unit-i),abs(t.j/unit-j))>(unit===4?6:8))map.delete(key)
  }
 }
 function support(x,z){
  let h=footing(x,z)
  if(den){
   const {work,dx,dz,progress}=den.site,u=x-work.x,v=z-work.z
   h+=earthwork(u*dx+v*dz,v*dx-u*dz,progress)
  }
  for(const ob of near(x,z)){
   if(ob.type!=='tree'||abs(x-ob.x)>2||abs(z-ob.z)>2||!ob.roots)continue
   for(const {a,b} of ob.roots){
    const dx=b.x-a.x,dz=b.z-a.z
    const t=clamp(((x-a.x)*dx+(z-a.z)*dz)/(dx*dx+dz*dz),0,1)
    const top=mix(a.r,b.r,t)**2-(x-a.x-dx*t)**2-(z-a.z-dz*t)**2
    if(top>0)h=max(h,mix(a.y,b.y,t)+Math.sqrt(top))
   }
  }
  return h
 }
 return {N:129,step:.125,surge,level,flooded,setDen,setStructures,setCliffs,broken,breakTree,landTree,setFrost,snowLine,ice,footing,ground,support,near,patch,prune}
}
export function offset(b,x,z){
 let u=x-b.x,v=z-b.z
 if(b.half){
  const p=clamp(b.dx*u+b.dz*v,-b.half,b.half)
  u-=b.dx*p;v-=b.dz*p
 }
 return {u,v,d:hypot(u,v)}
}
export function distance(b,x,z){return offset(b,x,z).d-b.r}
export const shape=[[.993,.27],[.51,.413],[-.04,.454],[-.584,.441],[-.87,.291]]
function overlap(world,x,z,angle,skip=null){
 const c=cos(angle),s=sin(angle)
 let hit=null
 for(const block of world.near(x,z)){
  if(block===skip)continue
  for(const [f,r] of shape){
   let {u,v,d}=offset(block,x+c*f,z-s*f)
   const depth=r+block.r-d
   if(depth>0&&(!hit||depth>hit.depth))hit={block,depth,nx:u/(d||1),nz:v/(d||1),f}
  }
 }
 return hit
}
// The same support profile is shared by the rock mesh and paw placement.
export function rockHeight(b,x,z){
 const u=(x-b.x)/b.r,v=(z-b.z)/b.r,d=hypot(u,v)
 const a=Math.atan2(v,u)
 const edge=1+.046*cos(3*a+b.x*3.1)+.034*sin(5*a-b.z)
 const t=clamp(d/edge,0,1)
 return b.y+b.h*(1-1.22*t**3.25+.041*t*sin(a*4+b.x)+.05*u*sin(b.z*3))
}
export function topOf(ob,x,z){
 if(ob.type==='rock')return rockHeight(ob,x,z)
 const a=(x-ob.x)*ob.dx+(z-ob.z)*ob.dz
 if(abs(a)>ob.half)return -Infinity
 const d=(x-ob.x)*ob.dz-(z-ob.z)*ob.dx
 if(ob.fallen){
  const r=ob.r*(1-.94*((a+ob.half+.93)/(2*ob.half+.93))**2)
  if(abs(d)>r)return -Infinity
  return ob.ground(ob.x+ob.dx*a,ob.z+ob.dz*a)+r*.83+Math.sqrt(max(0,r*r-d*d))
 }
 if(abs(d)>ob.r)return -Infinity
 return mix(ob.y1,ob.y2,.5+.5*a/ob.half)+ob.r*.83+Math.sqrt(max(0,ob.r*ob.r-d*d))
}
const angleGap=(a,b)=>Math.atan2(sin(a-b),cos(a-b))
// Thin stems flex along an arc with a straight crown. The bear follows
// the same centreline as the trunk up to the moment the fibres part.
export const thinRadius=.205,splitHeight=.70
export function stemAt(f,h){
 const length=2.15,k=f.bend/length,l=clamp(h,0,length)
 const angle=k*l
 const u=abs(k)<.00001?0:(1-cos(angle))/k
 const v=abs(k)<.00001?l:sin(angle)/k
 const x=u+(h-l)*sin(angle),y=v+(h-l)*cos(angle)
 return {along:x*cos(f.turn)+y*sin(f.turn),up:y*cos(f.turn)-x*sin(f.turn),angle:angle+f.turn}
}
function snap(world,p,a){
 const f=a.flex,ob=a.ob
 a.stage='snap';a.elapsed=0
 a.release={x:p.x,y:p.y,z:p.z,angle:p.tilt}
 f.cracked=true;f.time=0;f.initial=f.bend
 p.snaps++
 world.breakTree(f,ob)
}
function advanceFall(world,p,a,dt){
 const f=a.flex,start=a.release
 a.elapsed+=dt
 const t=f.time=a.elapsed
 // Angular acceleration increases until the crown hits the ground.
 const duration=.76+.019*f.h
 const q=min(1,t/duration),bounce=max(0,t-duration)
 f.turn=(Math.PI*.5)*(q*.14+.86*q*q)-.079*sin(19*bounce)*exp(-9*bounce)
 f.bend=f.initial*(1-smooth(0,.71,q))
 f.settle=smooth(.74,1,q)
 if(q===1&&!f.down){
  f.down=true;world.landTree(f);p.crashes++
 }
 // Release the front grips, spring back from the break and absorb the landing.
 const u=min(1,t/a.dropTime),back=1-(1-u)**1.54
 p.x=mix(start.x,a.startX,back);p.z=mix(start.z,a.startZ,back)
 p.y=mix(start.y,a.base,u*u)+.065*sin(Math.PI*u)
 p.tilt=start.angle*(1-smooth(.03,.93,u))
 a.grip=1-smooth(0,.31,u)
 a.fall=u
 p.drive=0;p.gait=0
 if(u===1&&!a.landed){a.landed=true;p.land=.18;p.landings++}
 if(bounce>.31){
  f.turn=Math.PI*.5;f.done=true
  p.climb=null;p.tilt=0;p.endedClimb=true
 }
}
function treeRoute(world,p,ob){
 if(!ob.width||ob.h<4)return null
 const dx=ob.x-p.x,dz=ob.z-p.z,D=hypot(dx,dz)
 const gap=angleGap(Math.atan2(-dz,dx),p.yaw)
 if(D-ob.r>1.49||D-ob.r<.84||abs(gap)>.26)return null
 const yaw=p.yaw+gap
 for(let j=0;j<=5;j++){
  if(overlap(world,p.x,p.z,p.yaw+gap*j/5,ob))return null
 }
 const x=dx/D,z=dz/D
 for(let j=1;j<=6;j++){
  const l=D-j*(D-ob.width)/6
  for(const other of world.near(ob.x-l*x,ob.z-l*z)){
   if(other!==ob&&distance(other,ob.x-l*x,ob.z-l*z)<.5)return null
  }
 }
 const flex=ob.width<=thinRadius?{x:ob.x,y:ob.y,z:ob.z,dx:x,dz:z,width:ob.width,h:ob.h,
  bend:0,turn:0,settle:0,threshold:.86+.93*(ob.width/thinRadius)**2}:null
 return {tree:true,ob,flex,startX:p.x,startZ:p.z,dx:x,dz:z,D,radius:ob.r,startYaw:p.yaw,yaw,base:p.y,
  height:min(4.3,ob.h*.32),grip:0,bark:ob.width,rise:0,progress:0,stage:'rear',elapsed:0,direction:1}
}
function advanceTree(world,p,a,dt,input){
 if(a.stage==='snap')return advanceFall(world,p,a,dt)
 const prev=a.progress,limit=.94+a.height/1.49
 a.elapsed+=dt
 if(a.stage==='rest'){
  if(a.elapsed>.62||input.forward<.01){a.stage='back';a.direction=-1}
 }else{
  if(a.direction>0&&prev>.95&&(input.forward<.04||abs(input.turn)>.65)){
   a.direction=-1;a.stage='back'
  }
  a.progress=clamp(prev+dt*a.direction*(a.direction<0?1.13:1),0,limit)
  if(a.progress>=limit){a.elapsed=0;a.stage='rest'}
  else if(a.progress>.94&&a.direction>0)a.stage='ascend'
 }
 const t=a.progress,u=smooth(.08,.94,t)
 const v=clamp((t-.94)/(limit-.94),0,1)
 a.rise=a.height*v
 const angle=p.tilt=u*Math.PI*.5
 const bend=u*((1.31+a.rise)/a.ob.h)**2
 const diameter=a.ob.width*(1.027-.94*bend)
 const reach=diameter*.84+(a.D-diameter*.84)*cos(angle)**2
 p.yaw=mix(a.startYaw,a.yaw,smooth(0,.27,t))
 p.x=a.ob.x-a.dx*reach+bend*(a.ob.leanX||0);p.z=a.ob.z-a.dz*reach+bend*(a.ob.leanZ||0)
 p.y=mix(a.base,a.ob.y,u)+1.08*sin(angle)+a.rise
 if(a.flex){
  const f=a.flex
  const load=clamp((a.rise+.33*u)/(f.threshold+.33),0,1)
  f.bend=(.51+.12*(1-f.width/thinRadius))*u*load*(.93+.07*sin(8*t))
  const center=stemAt(f,1.08+a.rise-splitHeight)
  p.x+=center.along*a.dx;p.z+=center.along*a.dz
  p.y+=center.up-(1.08+a.rise-splitHeight)+diameter*.84*sin(center.angle)
  p.tilt-=center.angle
  if(a.rise>=f.threshold&&a.direction>0){
   a.dropTime=Math.sqrt(2*max(.3,p.y-a.base)/9.81)
   snap(world,p,a)
  }
 }
 a.bark=diameter;a.grip=u
 const delta=abs(t-prev)
 p.drive=a.direction;p.steer=0;p.travel+=delta*1.46;p.phase+=delta*1.67
 p.gait=damp(p.gait,delta>0?.76:0,10,dt)
 if(t<=0&&a.direction<0){
  p.climb=null;p.tilt=0;p.gait=0;p.drive=0;p.endedClimb=true
 }
}
function route(world,p,ob){
 if(ob.type==='tree')return treeRoute(world,p,ob)
 if(ob.type==='stump'||ob.type==='den'||ob.type==='structure'||ob.h>1.28)return null
 let x=ob.x,z=ob.z
 if(ob.type==='log'){
  const along=clamp((p.x-x)*ob.dx+(p.z-z)*ob.dz,-ob.half+.39,ob.half-.39)
  x+=along*ob.dx;z+=along*ob.dz
 }
 let dx=x-p.x,dz=z-p.z,D=hypot(dx,dz)
 if(D-ob.r>1.53||D<.1)return null
 dx/=D;dz/=D
 const yaw=Math.atan2(-dz,dx),gap=angleGap(yaw,p.yaw)
 if(abs(gap)>(ob.type==='log'?.74:.53))return null
 let across=ob.type==='log'?abs(dx*ob.dz-dz*ob.dx):1
 if(across<.58)return null
 const radius=ob.r/across,exit=radius+1.52
 const maxRise=topOf(ob,x,z)-world.ground(p.x,p.z)
 if(maxRise>1.46||maxRise<.07)return null
 // Check the whole swept body, including the landing. Only the chosen
 // obstacle is excluded. No teleport through a second trunk or boulder.
 for(let i=0;i<8;i++){
  if(overlap(world,p.x,p.z,p.yaw+gap*i/7,ob))return null
 }
 for(let d=-D;d<=exit+.11;d+=.105){
  const u=x+dx*d,v=z+dz*d
  if(overlap(world,u,v,yaw,ob))return null
 }
 if(ob.type==='log'){
  for(const s of [-1,1])if(abs((x-ob.x+dx*exit)*ob.dx+(z-ob.z+dz*exit)*ob.dz)<ob.half &&
    distance(ob,x+dx*exit+dz*s*.21,z+dz*exit-dx*s*.21)<1.07)return null
 }
 return {ob,x,z,dx,dz,D,radius,exit,yaw:p.yaw+gap,startYaw:p.yaw,stand:ob.type==='rock'&&ob.r>=.86}
}
export function findRoute(world,p,running=false){
 if(p.climb)return null
 // A collision can slow a sprint instantly, while releasing sprint leaves momentum.
 const canClimbTree=!running&&p.speed<=1.34&&p.run<.15
 let best=null,score=Infinity
 for(const ob of world.near(p.x,p.z)){
  if(ob.type==='tree'&&!canClimbTree)continue
  if(distance(ob,p.x,p.z)>1.53)continue
  const r=route(world,p,ob)
  if(!r)continue
  let cost=r.D-r.radius+1.36*abs(angleGap(p.yaw,r.yaw))
  if(cost<score){score=cost;best=r}
 }
 return best
}
// Reuse the swept route, including its body and landing clearance checks.
// Fit a ballistic arc to the actual profile, allowing for sloped approaches.
function jumpPlan(world,p,plan){
 const {ob,x,z,dx,dz,D,exit}=plan
 if(ob.type!=='rock'&&ob.type!=='log'||ob.h>1.22||D+exit>5.65)return null
 const endX=x+exit*dx,endZ=z+exit*dz,end=world.ground(endX,endZ)
 if(abs(end-p.y)>.86)return null
 for(const [f,r] of shape){
  for(const s of [-r,r]){
   const u=endX+dx*f-dz*s,v=endZ+dz*f+dx*s
   if(abs(world.ground(u,v)-end)>.49)return null
  }
 }
 const crown=(u,v)=>ob.type==='rock'&&distance(ob,u,v)>ob.r*.08?-Infinity:topOf(ob,u,v)
 const length=D+exit,load=.064
 const start=world.ground(p.x+length*load*dx,p.z+length*load*dz)
 const speed=clamp(p.speed,4.65,5.1)
 let height=max(.54,9.81/8*(length*(1-load)/speed)**2)
 for(let i=1;i<40;i++){
  const t=i/40,d=length*mix(load,1,t)-D
  for(const side of [-.23,0,.23]){
   const u=x+dx*d-dz*side,v=z+dz*d+dx*side
   const top=crown(u,v)
   const level=max(world.ground(u,v)-.08,top+.19)
   height=max(height,(level-mix(start,end,t))/(4*t*(1-t)))
  }
 }
 const duration=Math.sqrt(8*height/9.81)/(1-load)
 if(height>1.55||length/duration<3.28)return null
 return {...plan,crown,jump:true,stand:false,stage:'gather',elapsed:0,load,start,end,origin:p.y,
  height,duration,speed:length/duration,phase:p.phase,t:0,weight:0,lift:0}
}
function advanceJump(p,a,dt){
 a.elapsed+=dt
 const progress=min(1,a.elapsed/a.duration),t=a.t=clamp((progress-a.load)/(1-a.load),0,1)
 a.stage=progress<a.load?'gather':t<.5?'launch':'land'
 a.weight=smooth(0,a.load+.11,progress)*(1-smooth(.86,1,t))
 a.lift=4*t*(1-t)*a.height
 const d=mix(-a.D,a.exit,progress)
 const x=a.x+a.dx*d,z=a.z+a.dz*d
 p.travel+=hypot(x-p.x,z-p.z)
 p.x=x;p.z=z
 p.yaw=mix(a.startYaw,a.yaw,smooth(0,.24,progress))
 p.y=progress<a.load?mix(a.origin,a.start,progress/a.load):mix(a.start,a.end,t)+a.lift
 p.speed=a.speed;p.drive=1;p.steer=0;p.gait=1;p.run=1;p.stride=2.19
 // Resume the gallop on the next forepaw contact without cycling in midair.
 p.phase=mix(a.phase,Math.ceil(a.phase+.23)+.48,progress)
 if(progress>=1){
  p.climb=null;p.endedClimb=true;p.land=.18;p.landings++
 }
}
function startRoute(world,p,plan,input){
 plan.rushing=p.speed>1.95
 if(plan.tree){
  p.climb=plan
  p.speed=p.turn=p.impact=p.recoil=p.run=0
  return
 }
 if(input.run&&plan.rushing){
  const jump=jumpPlan(world,p,plan)
  if(jump){
   p.climb=jump;p.turn=p.impact=p.recoil=0
   return
  }
 }
 const {ob,x,z,dx,dz,D,exit,radius:r}=plan
 const surface=(u,v)=>max(world.support(u,v),topOf(ob,u,v))
 const point=(d,side)=>surface(x+dx*d-dz*side,z+dz*d+dx*side)
 const lanes=[]
 for(const front of [true,false])for(const side of [-1,1]){
  const off=front?.473:-.698
  const first=-D+off,last=exit+off
  const stops=[first]
  function insert(to){
   let from=stops.at(-1),n=Math.ceil((to-from)/.79)
   for(let j=1;j<=n;j++)stops.push(mix(from,to,j/n))
  }
  if(-r-.29>first+.16)insert(-r-.29)
  if(ob.type==='log')stops.push(-.045)
  else{
   const width=r*.53
   if(plan.stand){
    insert(-width)
    insert(width)
   }else{
    insert(-width)
    if(r>.5)insert(width)
   }
  }
  if(r+.23<last-.16)insert(r+.23)
  insert(last)
  lanes.push({front,side,off,stops})
 }
 p.climb={...plan,surface,lanes,point,stage:'align',elapsed:0,d:-D,direction:1,bodyLift:0}
 p.speed=p.turn=p.impact=p.recoil=p.run=0
}
function advanceRoute(world,p,dt,input){
 const a=p.climb
 if(a.jump)return advanceJump(p,a,dt)
 if(a.tree)return advanceTree(world,p,a,dt,input)
 a.elapsed+=dt
 if(a.stage==='align'){
  p.yaw=mix(a.startYaw,a.yaw,smooth(0,a.rushing?.14:.24,a.elapsed))
  p.gait=damp(p.gait,0,15,dt)
  if(a.elapsed<(a.rushing?.14:.24))return
  a.stage='up';a.elapsed=0
 }
 const was=a.d
 if(a.stage==='perch'){
  if(a.elapsed>.12&&(abs(input.forward)>.11||abs(input.turn)>.18)){
   a.direction=input.forward<0?-1:1
   a.stage='down';a.elapsed=0
  }
 }else{
  const rate=clamp(1.47-.32*a.ob.h,.86,1.45)*(input.run?1.62:1)
  a.d+=a.direction*dt*rate*mix(.55,1,smooth(0,.22,a.elapsed))
  if(a.stand&&a.stage==='up'&&a.d>=0){a.d=0;a.stage='perch';a.elapsed=0}
  if(!a.stand&&a.d>0)a.stage='down'
 }
 const done=a.d>=a.exit||a.d<=-a.D&&a.direction<0
 a.d=clamp(a.d,-a.D,a.exit)
 p.x=a.x+a.dx*a.d;p.z=a.z+a.dz*a.d
 const moved=abs(a.d-was)
 p.travel+=moved;p.phase+=moved/1.26
 p.gait=damp(p.gait,moved>0?.76:0,10,dt)
 p.drive=a.direction;p.steer=0
 const base=world.ground(p.x,p.z)
 // The shoulders rise before the pelvis. Smooth the envelope separately
 // from the paw contacts to keep the belly above a narrow log.
 a.level=(rel)=>{
  const d=a.d+rel,w=a.ob.type==='log'?.63:.53
  let top=a.point(0,0)
  const h=world.ground(a.x+a.dx*d,a.z+a.dz*d)
  const weight=1-smooth(max(.055,a.radius*.65),a.radius+w,abs(d))
  return mix(h,max(h,top),weight)
 }
 const front=a.level(.48),rear=a.level(-.61)
 a.bodyLift=max(0,(front+rear)*.5-base)
 p.y=(front+rear)*.5
 if(done){
  p.climb=null;p.gait=0;p.drive=0;p.y=base;p.endedClimb=true
 }
}
// Plan a short detour only when the swept body is about to meet a solid.
// Work in the player's original heading so that passing a corner doesn't
// change the intended direction, even when backing away from a wall.
function detour(world,p,heading,sign,block,compact=false,escape=false){
 const c=cos(heading)*sign,s=sin(heading)*sign,step=.36
 const extent=block.r+(block.half?block.half*abs(block.dx*c-block.dz*s):0)
 const beyond=(block.x-p.x)*c-(block.z-p.z)*s+extent+1.6
 const end=clamp(Math.ceil(beyond/step),11,18)
 const center=escape?21:15,width=center*2+1,low=escape?-24:compact?-8:-5
 const facing=escape?p.yaw:heading,fx=cos(facing),fz=-sin(facing)
 const cache=new Int8Array((end-low+1)*width)
 const index=(i,j)=>(i-low)*width+j+center
 const point=(u,v)=>({x:p.x+c*u+s*v,z:p.z-s*u+c*v})
 // The full outline must fit even when a turn is too tight and the bear
 // needs to sidestep. Leave a little more room for the shoulders on bends.
 function fits(x,z,margin){
  for(const ob of world.near(x,z)){
   if(compact){
    if(distance(ob,x,z)<.52+margin)return false
    continue
   }
   const r=ob.r+margin
   const u=ob.x-x,v=ob.z-z
   if(abs(u)>1.3+r+(ob.half||0)||abs(v)>1.3+r+(ob.half||0))continue
   for(const [f,w] of shape){
    let a=u-fx*f,b=v-fz*f
    if(ob.half){
     const t=clamp(a*ob.dx+b*ob.dz,-ob.half,ob.half)
     a-=t*ob.dx;b-=t*ob.dz
    }
    if(a*a+b*b<(w+r)**2)return false
   }
  }
  return true
 }
 function free(i,j){
  const k=index(i,j)
  if(!cache[k]){
   const q=point(i*step,j*step)
   cache[k]=fits(q.x,q.z,escape?.007:min(.095,.029*(abs(i)+abs(j))))?1:-1
  }
  return cache[k]>0
 }
 const root={i:0,j:0,x:p.x,z:p.z,g:0,f:0}
 const open=[root],cost=new Float64Array(cache.length).fill(Infinity)
 cost[index(0,0)]=0
 let finish=null,best=Infinity,edge=null
 for(let n=0;n<(escape?1650:440)&&open.length;n++){
  let id=0
  for(let k=1;k<open.length;k++)if(open[k].f<open[id].f)id=k
  const a=open[id]
  open[id]=open[open.length-1];open.pop()
  if(a.f>=best)break
  if(a.g>cost[index(a.i,a.j)])continue
  if(abs(a.j)===center&&(!edge||a.i>edge.i))edge=a
  if(a.i===end){
   const score=a.g+abs(a.j)*1.4
   if(score<best){best=score;finish=a}
   continue
  }
  for(let di=1;di>=-1;di--)for(let dj=-1;dj<=1;dj++){
   const i=a.i+di,j=a.j+dj
   if(!di&&!dj||i<low||abs(j)>center)continue
   const k=index(i,j)
   const g=a.g+(di&&dj?1.414:1)+.014*abs(j)+(di<0 ? .45 : 0)
   if(g>=cost[k]||!free(i,j))continue
   if(di&&dj&&!free(a.i,j)&&!free(i,a.j))continue
   cost[k]=g
   const q=point(i*step,j*step)
   open.push({...q,i,j,g,f:g+end-i+.4*abs(j),prev:a})
  }
 }
 // A turnable body fits around tighter bends than a rigid outline.
 // On a very long bank or fence follow its edge and look again further along.
 if(!finish&&!escape&&!compact)return detour(world,p,heading,sign,block,false,true)
 if(!finish)finish=edge
 if(!finish&&escape)return detour(world,p,heading,sign,block,true)
 if(!finish)return null
 const path=[]
 for(let a=finish;a;a=a.prev)path.push(a)
 // Remove grid corners only where the complete body can travel the shortcut.
 const waypoints=[]
 for(let i=path.length-1;i>0;){
  const a=path[i]
  let j=0
  outer:for(;j<i-1;j++){
   const b=path[j],count=Math.ceil(hypot(a.x-b.x,a.z-b.z)/.15)
   for(let k=1;k<count;k++){
    const t=k/count
    if(!fits(mix(a.x,b.x,t),mix(a.z,b.z,t),escape?.007:min(.075,.018*k)))continue outer
   }
   break
  }
  waypoints.push(path[j]);i=j
 }
 return {heading,sign,waypoints,block,escape,check:p.clock+.52,x:p.x,z:p.z}
}
function blocker(world,p,sign,running){
 const dx=cos(p.yaw)*sign,dz=-sin(p.yaw)*sign
 for(let d=.15;d<=(running?1.96:1.21);d+=.15){
  const hit=overlap(world,p.x+d*dx,p.z+d*dz,p.yaw)
  if(!hit)continue
  const b=hit.block
  // Leave the last step to the climbing / jumping solver. A failed
  // landing check there will still allow a detour before impact.
  if(sign>0&&d>.23&&(b.type==='rock'&&b.h<=1.28||
    b.type==='log'&&b.h<=1.28&&abs(dx*b.dz-dz*b.dx)>.58||
    b.type==='tree'&&!running&&b.width&&abs((b.x-p.x)*dz-(b.z-p.z)*dx)<.65))return null
  return b
 }
 return null
}
export function player(world){
 const floorAt=world.footing||world.ground
 const p={x:0,z:0,y:world.ground(0,0),yaw:0,speed:0,turn:0,clock:0,phase:.13,
  impact:0,force:0,side:0,kind:'',recoil:0,gait:0,drive:0,steer:0,travel:0,hitCount:0,tilt:0,run:0,stride:1.247,climb:null,land:0,landings:0,snaps:0,crashes:0}
 let lastTree=null,retreat=0,stalled=0
 let lastContact=null,contactTime=0,cooldown=0,bypass=null,scanAt=0,impulseX=0,impulseZ=0
 function tick(dt,input){
  p.clock+=dt;p.land=max(0,p.land-dt)
  p.assist=0
  if(p.working||p.signal){
   p.speed=p.turn=p.steer=p.drive=retreat=impulseX=impulseZ=0
   p.run=p.impact=p.recoil=stalled=0;bypass=null;scanAt=0
   p.gait=damp(p.gait,p.aligning?.57:0,13,dt)
   p.y=floorAt(p.x,p.z)
   return
  }
  if(p.climb){
   const a=p.climb
   advanceRoute(world,p,dt,input)
   if(!p.climb&&a.tree){
    lastTree=a.flex?.stump||a.ob
    // Pick a clear side of the trunk to resume travel after backing down.
    retreat=0
    for(const delta of [.98,-.98,1.35,-1.35]){
     const yaw=p.yaw+delta
     if(!overlap(world,p.x+.86*cos(yaw),p.z-.86*sin(yaw),yaw)){
      retreat=delta;break
     }
    }
   }
   return
  }
  if(lastTree&&(distance(lastTree,p.x,p.z)>2.22||input.forward<=0))lastTree=null
  if(!lastTree||abs(input.turn)>.1)retreat=0
  if(retreat){
   const amount=clamp(retreat,-dt*2.7,dt*2.7)
   if(!overlap(world,p.x,p.z,p.yaw+amount))p.yaw+=amount
   retreat-=amount
   if(abs(retreat)<.001)retreat=0
   return
  }
  const manual=abs(input.turn)>.12||input.aim,sign=Math.sign(input.forward)
  if(abs(input.forward)<.12)stalled=0
  if(manual&&(!bypass?.escape||abs(input.turn)>.48)||abs(input.forward)<.12||bypass&&sign!==bypass.sign){
   bypass=null;scanAt=0
  }
  if(!bypass&&input.forward>.14&&!manual&&abs(p.turn)<.65){
   const route=findRoute(world,p,input.run)
   if(route&&route.ob!==lastTree){
    startRoute(world,p,route,input)
    impulseX=impulseZ=0
    return
   }
  }
  cooldown-=dt;contactTime-=dt
  p.impact=max(0,p.impact-dt*1.34)
  const strength=p.impact
  p.recoil=p.force*sin((1-strength)*Math.PI*1.21)*strength*1.8
  if(!manual&&abs(input.forward)>=.12&&!bypass&&p.clock>=scanAt){
   const block=blocker(world,p,sign,input.run)
   if(block)bypass=detour(world,p,p.yaw,sign,block)
   scanAt=p.clock+(block ? .22 : input.run ? .025 : .055)
  }
  const px=p.x,pz=p.z,oldYaw=p.yaw
  let desired=input.forward*(sign<0?.93:input.run?4.85-.54*(p.oldAge||0):1.13)
  if(world.flooded?.(px,pz))desired*=.46
  else if(floorAt(px,pz)<water&&bankDistance(px,pz)<.55)desired*=.62*(1+.08*(p.swimming||0))
  const turnRate=input.run?2.54:mix(3.92,3.04,min(1,abs(p.speed)))
  p.turn=damp(p.turn,input.turn*turnRate,manual?17:25,dt)
  let yaw=oldYaw+p.turn*dt,driveYaw=yaw
  if(bypass){
   const a=bypass,path=a.waypoints
   const gap=q=>hypot(q.x-px,q.z-pz)
   const reach=.19+.059*abs(p.speed)
   while(path.length&&gap(path[0])<reach)path.shift()
   const q=path[0]
   if(q){
    driveYaw=Math.atan2(sign*(pz-q.z),sign*(q.x-px))
    const bend=angleGap(driveYaw,a.heading)
    const target=a.heading+clamp(bend,-1.02,1.02)
    // Back or side-step out of a pocket before swinging the shoulders round.
    yaw=a.escape?oldYaw:oldYaw+clamp(angleGap(target,oldYaw),-3.5*dt,3.5*dt)
    desired*=1-.47*smooth(.28,1.57,abs(bend))
   }else{
    driveYaw=a.heading
    yaw=oldYaw+clamp(angleGap(a.heading,oldYaw),-3.5*dt,3.5*dt)
    if(abs(angleGap(a.heading,yaw))<.001){bypass=null;scanAt=0}
   }
   if(bypass&&a.check<=p.clock){
    if(hypot(a.x-px,a.z-pz)<.12*abs(input.forward)){
     bypass=detour(world,p,a.heading,sign,a.block,false,true);scanAt=0
    }
    a.x=px;a.z=pz;a.check=p.clock+.52
   }
  }
  p.speed=damp(p.speed,desired,abs(desired)>.05?bypass?10:6.8:14,dt)
  const dx=(cos(driveYaw)*p.speed+impulseX)*dt,dz=(-sin(driveYaw)*p.speed+impulseZ)*dt
  impulseX*=exp(-12*dt);impulseZ*=exp(-12*dt)
  let x=px+dx,z=pz+dz
  let contact=null
  // Don't pin the shoulders against a wall while turning into a narrow gap.
  if(bypass&&overlap(world,x,z,yaw)){
   const straight=oldYaw+clamp(angleGap(bypass.heading,oldYaw),-3.5*dt,3.5*dt)
   if(!overlap(world,x,z,straight))yaw=straight
   else if(!overlap(world,x,z,oldYaw))yaw=oldYaw
  }
  for(let i=0;i<7;i++){
   const h=overlap(world,x,z,yaw)
   if(!h)break
   if(!contact)contact=h
   x+=h.nx*(h.depth+.00001);z+=h.nz*(h.depth+.00001)
  }
  if(overlap(world,x,z,yaw)){
   // In a narrow passage rotation can fail while forward travel still fits.
   if(!overlap(world,px+dx,pz+dz,oldYaw)){
    x=px+dx;z=pz+dz;yaw=oldYaw
   }else{
    x=px;z=pz
    if(overlap(world,x,z,yaw))yaw=oldYaw
   }
  }
  if(bypass)p.assist=angleGap(yaw,bypass.heading)
  if(contact){
   const {block,nx,nz,f}=contact
   let approach=max(0,-(dx*nx+dz*nz)/dt)
   if(!bypass&&cooldown<=0&&(lastContact!==block||contactTime<=0)&&approach>.38){
    p.kind=block.type;p.hitCount++
    p.side=(nx*sin(yaw)+nz*cos(yaw))>=0?1:-1
    p.front=f>=0?1:-1
    p.force=clamp(.39+.32*approach+.08*abs(p.turn),.42,1.13)
    p.impact=1;cooldown=.84
    impulseX=nx*p.force*.76;impulseZ=nz*p.force*.76
    p.hitX=x+cos(yaw)*f-nx*.34;p.hitZ=z-sin(yaw)*f-nz*.34
    p.hitY=world.ground(p.hitX,p.hitZ)+min(.94,block.h*.73)
   }
   lastContact=block;contactTime=.6
   if(!bypass&&approach>abs(p.speed)*.71)p.speed*=.46
  }
  p.x=x;p.z=z;p.yaw=yaw
  const dist=hypot(x-px,z-pz),yawDelta=yaw-oldYaw
  // Replan on actual obstruction even if a small steering input cancelled
  // the predictive path. A deliberate hard turn still has priority.
  if(contact&&abs(input.forward)>=.12&&abs(input.turn)<=.48&&dist<dt*.24*abs(input.forward)){
   stalled+=dt
   if(stalled>.32){
    const heading=bypass?.heading??yaw
    bypass=detour(world,p,heading,sign,contact.block,false,true)
    stalled=0;scanAt=p.clock+.28
    impulseX=impulseZ=0
   }
  }else stalled=max(0,stalled-dt*2)
  const step=dist+abs(yawDelta)*.395
  p.travel+=dist
  p.run=damp(p.run,smooth(1.34,3.97,dist/dt),10,dt)
  p.stride=mix(1.247,2.19,p.run)
  p.phase+=step/p.stride
  p.drive=damp(p.drive,clamp(((x-px)*cos(yaw)-(z-pz)*sin(yaw))/(step||1),-1,1),12,dt)
  p.steer=damp(p.steer,clamp(yawDelta*.395/(step||1),-1,1),11,dt)
  p.gait=damp(p.gait,smooth(.01,.5,step/dt),12,dt)
  p.y=damp(p.y,floorAt(x,z),17,dt)
 }
 return {p,step(dt,input){
  const n=Math.max(1,Math.ceil(dt*90))
  for(let j=0;j<n;j++)tick(dt/n,input)
 }}
}
// Sweep the camera boom against tree trunks, boulders, fallen logs and slopes.
export function boom(world,a,b,skip){
 const length=Math.hypot(b.x-a.x,b.y-a.y,b.z-a.z)
 for(let d=.28;d<length;d+=.105){
  let t=d/length,x=mix(a.x,b.x,t),z=mix(a.z,b.z,t),y=mix(a.y,b.y,t)
  if(y<(world.footing||world.ground)(x,z)+.24)return max(.16,d-.23)
  for(const ob of world.near(x,z)){
   if(ob===skip||distance(ob,x,z)>=.28)continue
   if(y>=(ob.fallen?world.ground(x,z):ob.y)+ob.h+.26)continue
   if(ob.type==='rock'&&y>rockHeight(ob,x,z)+.29)continue
   return max(.16,d-.22)
  }
 }
 return length
}
