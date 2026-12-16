// Bake prototypes (tools/aiverse/bake/bake.sh) from the original three.js generators (forest.js / world.js at 4f903fe) into raw batches.
globalThis.matchMedia=()=>({matches:false});globalThis.self=globalThis;
const SRC=new URL(process.argv[2].replace(/\/?$/,'/'),'file://').href.replace(/\/$/,''), OUT=process.argv[3];
const T=await import(SRC+'/three.module.min.js');
const F=await import(SRC+'/forest.js');
const W=await import(SRC+'/world.js');
const fs=await import('fs');
const {Batch,spruce,crown,tapered,spray,fan,boulder,cushion}=F;
const V=(...a)=>new T.Vector3(...a),{sin,cos,floor}=Math;
const world=W.buildWorld();
const kTreeH={pine_young:7,pine:14,pine_tall:22,birch:13};
// collect candidates
const trees=[],rocks=[],logs=[];
for(let i=-6;i<6;i++)for(let j=-6;j<6;j++){const t=world.patch(i,j);for(const x of t.trees)trees.push({t:x,i,j});for(const r of t.rocks)rocks.push(r);for(const l of t.logs)logs.push(l)}
const cls=t=>t.birch?'birch':t.h>17?'pine_tall':t.h>11?'pine':'pine_young';
function pick(name){
  const c=trees.filter(x=>cls(x.t)===name);
  const rs=c.map(x=>x.t.width/x.t.h).sort((a,b)=>a-b),med=rs[rs.length>>1];
  c.sort((a,b)=>Math.abs(a.t.h-kTreeH[name])/kTreeH[name]+Math.abs(a.t.width/a.t.h-med)/med-(Math.abs(b.t.h-kTreeH[name])/kTreeH[name]+Math.abs(b.t.width/b.t.h-med)/med));
  return c.slice(0,4);
}
function dump(b,ox,oy,oz,s=1,sy=s){
  const pos=b.pos.map((v,k)=>(v-[ox,oy,oz][k%3])*(k%3===1?sy:s));
  return {pos,norm:b.norm,uv:b.uv,info:b.info,idx:b.idx};
}
const out={};
for(const name of Object.keys(kTreeH)){
  pick(name).forEach(({t:tree,i,j},vi)=>{
    const rng=W.randomSeed(W.hash(i,j,909)),velvet=W.randomSeed(W.hash(i,j,6309));
    const wood=new Batch(),foliage=new Batch(),mat=new Batch();
    const {x,y,z,h,width:r,birch}=tree;
    const leanX=0,leanZ=0;
    const id=birch?9:0,a=V(x,y-.23,z),lean=V(leanX,0,leanZ);
    const trunk=t=>a.clone().add(V(0,h*t,0)).addScaledVector(lean,t*t);
    spruce(wood,trunk,id,r,h,x*.731);
    if(!birch)crown(wood,foliage,trunk,r,h,x,z);
    const low=birch?.25:.31,count=birch?32:0;
    for(let j=0;j<count;j++){
      let t=W.mix(low,.994,j/count),angle=j*2.39+sin(2*x)+rng()*.7;
      let start=trunk(t);
      let len=(birch?2.45:3.1)*(.48+rng()*.52)*(.21+.79*(1-(t-low)/(1-low))**.61)*(h/14)**.54;
      let rise=birch?len*(.5+.46*rng()):len*(-.36+.56*rng()+.29*t);
      if(j%3===0)tapered(wood,start,start.clone().add(V(cos(angle)*len*.84,rise*.89,sin(angle)*len*.84)),r*.147,.014,id,4);
      spray(foliage,start,angle,len*(.78+rng()*.47),len*1.17,rise,-len*.106,rng()*.86-.43,birch?5:4,.64+rng()*.46);
    }
    for(let j=0;j<6;j++){
      let t=.13+low*rng()*.62,angle=j*1.26+rng();
      let aa=trunk(t),length=r*(1.2+1.6*rng());
      const bb=aa.clone().add(V(cos(angle)*length,-.42*length,sin(angle)*length));
      tapered(wood,aa,bb,r*.085,.009,id,4);
      if(!birch&&j%3===0)fan(foliage,bb,angle,.59,.46,-.31,.37,14,.82);
    }
    for(const {a:ra,b:rb} of tree.roots||[])tapered(wood,V(ra.x,ra.y,ra.z),V(rb.x,rb.y,rb.z),ra.r,rb.r,0,6,false,.78);
    const ground=()=>y, snow=(u,v)=>world.snowLine?world.snowLine(u,v):0;
    for(let k=0;k<14;k++){const f=k*2.39+tree.z,d=tree.width*(1.15+velvet()*1.23);
      cushion(mat,ground,snow,tree.x+d*cos(f),tree.z+d*sin(f),tree.width*(.54+.51*velvet()),f,.82+.24*velvet());}
    const s=kTreeH[name]/h;
    if(vi===0){
      // forest.js farForest(): the distant version of the same stem, a five-sided trunk and 24 crossed twig cards
      const far=new Batch(),up=V(0,1,0),rf=W.randomSeed(W.hash(i,j,909)),top=a.clone().add(V(0,h,0)),k=far.next;
      for(let q=0;q<5;q++){const f=2*Math.PI*q/5,c=cos(f),sn=sin(f);
        far.add(a.clone().add(V(c*r,0,sn*r)),V(c,0,sn),0,0,20,.75,Number(birch));
        far.add(top.clone().add(V(c*.036,0,sn*.036)),V(c,0,sn),0,1,20,1.3,Number(birch));
        const m=k+q*2,n=k+(q+1)%5*2;far.quad(m,m+1,n,n+1);}
      for(let jj=0;jj<24;jj++){
        const t=.23+jj*.031,f=jj*2.4+x,w=(.62+rf()*.49)*Math.pow(h/14,.56)*(1.04-t)*4.73;
        const o=a.clone().lerp(top,t),q=far.next;
        for(let v=0;v<=1;v++)for(const side of [-1,1]){
          const dir=V(cos(f)*v-sin(f)*side*.69,(-.61+.37*rf())*v+.32*side,sin(f)*v+cos(f)*side*.69);
          far.add(o.clone().addScaledVector(dir,w),up,(side+1)*.5,v,21,.75+.42*t,Number(birch));}
        far.quad(q,q+1,q+2,q+3);}
      out[`${name}_far`]={wood:dump(far,x,y,z,s)};
    }
    out[`${name}_${vi}`]={wood:dump(wood,x,y,z,s),foliage:dump(foliage,x,y,z,s),ground:dump(mat,x,y,z,s),h,r};
  });
}
// rocks: big = boulder (r>.9), else rock
for(const [name,big,R,H] of [['rock',false,.55,.57],['boulder',true,1.3,1.45]]){
  const c=rocks.filter(r=>(r.r>.9)===big).sort((a,b)=>Math.abs(a.r-R)-Math.abs(b.r-R)).slice(0,4);
  c.forEach((r,vi)=>{const b=new Batch();boulder(b,r);out[`${name}_${vi}`]={wood:dump(b,r.x,r.y,r.z,R/r.r,H/r.h),r:r.r,h:r.h};});
}
// logs: along +x, centred
logs.sort((a,b)=>Math.abs(a.r-.24)-Math.abs(b.r-.24)).slice(0,2).forEach((o,vi)=>{
  const b=new Batch(),rng=W.randomSeed(7+vi);
  const half=1.6,r=.24;
  const a=V(-half,0,0),e=V(half,0,0);
  tapered(b,a,e,r,r*.94,0,15,true,.88);
  for(let i=0;i<5;i++){const p=a.clone().lerp(e,.09+i*.18),d=(i%2?1:-1)*(.35+rng()*.23);
    tapered(b,p,p.clone().add(V(.26,-.013+rng()*.12,-d)),r*.28,.018,0,5,true);}
  out[`log_${vi}`]={wood:dump(b,0,0,0,1)};
});
fs.writeFileSync(OUT,JSON.stringify(out));
console.log(Object.entries(out).map(([k,v])=>k+':'+(v.wood.pos.length/3)+'/'+((v.foliage?.pos.length||0)/3)).join(' '));
