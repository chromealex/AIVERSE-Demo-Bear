import * as T from './three.module.min.js'

import {canopyMap,sunWorld} from './bear.js'

// The focal plane follows the animal, independently of the camera boom.
// Screen effects work in display space, just like the custom fur material.
export function makeLens(renderer,camera){
 const touch=matchMedia('(pointer:coarse)').matches
 const depth=new T.DepthTexture(1,1,T.UnsignedIntType)
 const target=new T.WebGLRenderTarget(1,1,{depthTexture:depth,samples:Math.min(touch?2:4,renderer.capabilities.maxSamples)})
 const merged=new T.WebGLRenderTarget(1,1,{depthTexture:new T.DepthTexture(1,1,T.UnsignedIntType)})
 const copy=new T.Mesh(new T.PlaneGeometry(2,2),new T.ShaderMaterial({
  uniforms:{imageMap:{value:target.texture},zMap:{value:depth}},
  vertexShader:`varying vec2 coord;
   void main(){coord=uv;gl_Position=vec4(position.xy,0.,1.);}`,
  fragmentShader:`varying vec2 coord;uniform sampler2D imageMap,zMap;
   void main(){gl_FragColor=texture2D(imageMap,coord);gl_FragDepth=texture2D(zMap,coord).r;}`,
  depthFunc:T.AlwaysDepth,depthWrite:true
 }))
 copy.renderOrder=-999;copy.frustumCulled=false
 const screen=new T.Scene(),eye=new T.OrthographicCamera(-1,1,1,-1,0,1)
 const air=new T.WebGLRenderTarget(1,1,{depthBuffer:false})
 const mist=new T.Scene()
 const haze=new T.ShaderMaterial({depthTest:false,depthWrite:false,
  uniforms:{...canopyMap,depthMap:{value:depth},inv:{value:new T.Matrix4()},eyePos:{value:camera.position},sun:{value:sunWorld}},
  vertexShader:`varying vec2 coord;
   void main(){coord=uv;gl_Position=vec4(position.xy,0.,1.);}`,
  fragmentShader:`
  varying vec2 coord;
  uniform sampler2D grove,depthMap;
  uniform mat4 inv,groveVP;
  uniform vec3 eyePos,sun;
  void main(){
   vec4 farPoint=inv*vec4(coord*2.-1.,texture2D(depthMap,coord).x*2.-1.,1.);
   vec3 path=farPoint.xyz/farPoint.w-eyePos;
   float len=min(54.,length(path));
   vec3 dir=normalize(path);
   float mu=clamp(dot(dir,sun),0.,1.);
   // Forward scattering in a light ground fog, evaluated up to opaque depth.
   float phase=.11+.66*pow(mu,5.)+.58*pow(mu,26.);
   float jitter=fract(52.982*fract(dot(gl_FragCoord.xy,vec2(.06711,.005837))));
   vec3 start=(groveVP*vec4(eyePos,1.)).xyz*.5+.5;
   vec3 delta=(groveVP*vec4(dir,0.)).xyz*.5;
   float scatter=0.,transmission=1.;
   const int samples=${touch?28:58};
   float stride=len/float(samples);
   for(int i=0;i<samples;i++){
    float u=stride*(float(i)+jitter);
    vec3 q=start+delta*u;
    vec3 pos=eyePos+dir*u;
    float lit=1.-smoothstep(.00046,.0017,q.z-texture2D(grove,q.xy).x);
    float edge=max(abs(q.x-.5),abs(q.y-.5));
    lit=mix(lit,.33,smoothstep(.435,.498,edge));
    float layer=sin(.42*pos.z+.19*pos.x)*sin(.28*pos.x-.17*pos.z);
    float fog=.012+.032*exp(-.203*max(0.,pos.y-1.6+layer*2.35));
    float extinction=exp(-fog*stride);
    scatter+=transmission*(1.-extinction)*lit;
    transmission*=extinction;
   }
   vec3 c=vec3(1.,.724,.365)*scatter*phase*1.42;
   c+=vec3(.11,.072,.036)*pow(mu,48.)*smoothstep(5.,29.,len);
   gl_FragColor=vec4(c,clamp(len/54.,0.,1.));
  }`})
 mist.add(new T.Mesh(new T.PlaneGeometry(2,2),haze))
 const uniforms={shafts:{value:air.texture},colour:{value:target.texture},zbuffer:{value:depth},pixel:{value:new T.Vector2()},
  focus:{value:4.7},film:{value:0},planes:{value:new T.Vector2(camera.near,camera.far)}}
 const material=new T.ShaderMaterial({uniforms,depthTest:false,depthWrite:false,
  vertexShader:`varying vec2 coord;
   void main(){coord=uv;gl_Position=vec4(position.xy,0.,1.);}`,
  fragmentShader:`
  varying vec2 coord;
  uniform sampler2D colour,zbuffer,shafts;
  uniform float focus,film;
  uniform vec2 pixel,planes;
  float distanceAt(vec2 xy){
   float d=texture2D(zbuffer,xy).r;
   return planes.x*planes.y/(planes.y*(1.-d)+planes.x*d);
  }
  void main(){
   vec2 xy=coord;
   float z=distanceAt(xy);
   float farBlur=smoothstep(focus+2.3,focus+21.,z);
   float nearBlur=1.-smoothstep(1.1,max(1.3,focus-1.08),z);
   float blur=max(farBlur,nearBlur);
   float radius=blur*(1.85+1.4*nearBlur+film*2.46);
   vec3 base=texture2D(colour,xy).rgb;
   vec3 lens=base,glow=vec3(0.);
   float total=1.;
   for(int i=0;i<8;i++){
    float a=2.39996*float(i);
    vec2 ray=vec2(cos(a),sin(a))*pixel;
    if(radius>.21){
     vec2 q=xy+ray*radius*sqrt((float(i)+1.)*.125);
     vec3 light=texture2D(colour,q).rgb;
     float w=1.+3.*smoothstep(.56,.92,light.g);
     lens+=light*w;total+=w;
    }
    vec3 wide=texture2D(colour,xy+ray*(3.+float(i)*1.46)).rgb;
    glow+=max(vec3(0.),wide-.56);
   }
   vec3 c=lens/total+glow*(.079+.035*film);
   // Depth-aware upsampling keeps sunbeams behind foreground silhouettes.
   vec3 rays=vec3(0.);
   float weight=0.;
   for(int i=0;i<4;i++){
    vec2 shift=vec2(float(i%2),float(i/2))-.5;
    vec4 s=texture2D(shafts,xy+shift*pixel*2.6);
    float w=1./(.4+abs(s.a*54.-min(z,54.)));
    rays+=w*s.rgb;
    weight+=w;
   }
   c+=rays/weight*(1.-c*.54);
   c=c/(1.+max(c-vec3(.79),vec3(0.))*.81);
   float luma=dot(c,vec3(.2126,.7152,.0722));
   c=mix(vec3(luma),c,.94);
   c+=vec3(.005,.017,.024)*(1.-smoothstep(.08,.39,luma));
   c*=vec3(1.07,1.045,1.027);
   c=mix(c,c*c*(3.-2.*c),.105);
   float grain=fract(52.982*fract(dot(gl_FragCoord.xy,vec2(.06711,.005837))))-.5;
   c+=grain*(.008+.009*film);
   gl_FragColor=vec4(c,1.);
  }`})
 const plane=new T.Mesh(new T.PlaneGeometry(2,2),material)
 plane.frustumCulled=false;screen.add(plane)
 const size=new T.Vector2()
 return (scene,body,cinema,dt)=>{
  renderer.getDrawingBufferSize(size)
  if(size.x!==target.width||size.y!==target.height){
   target.setSize(size.x,size.y)
   air.setSize(Math.ceil(size.x/4),Math.ceil(size.y/4))
   uniforms.pixel.value.set(1/size.x,1/size.y)
  }
  const f=camera.position.distanceTo(body.position)
  uniforms.focus.value+=(f-uniforms.focus.value)*(1-Math.exp(-9*dt))
  uniforms.film.value+=(Number(cinema)-uniforms.film.value)*(1-Math.exp(-5*dt))
  renderer.setRenderTarget(target);renderer.render(scene,camera)
  const water=scene.userData.river
  if(water?.active){
   if(copy.parent!==water.layer)water.layer.add(copy)
   merged.setSize(size.x,size.y)
   water.U.bedColour.value=target.texture;water.U.bedDepth.value=depth
   water.U.screenSize.value.copy(size)
   water.U.planes.value.set(camera.near,camera.far)
   renderer.setRenderTarget(merged);renderer.render(water.layer,camera)
  }
  if(scene.userData.snow?.visible){
   const clear=renderer.autoClear
   renderer.autoClear=false
   renderer.render(scene.userData.snow,camera)
   renderer.autoClear=clear
  }
  uniforms.colour.value=water?.active?merged.texture:target.texture
  uniforms.zbuffer.value=haze.uniforms.depthMap.value=water?.active?merged.depthTexture:depth
  haze.uniforms.inv.value.multiplyMatrices(camera.matrixWorld,camera.projectionMatrixInverse)
  renderer.setRenderTarget(air);renderer.render(mist,eye)
  renderer.setRenderTarget(null);renderer.render(screen,eye)
 }
}
