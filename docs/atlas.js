import {elevation,bankDistance,hash} from './world.js'
import {trails,bounty,skills,thresholds,pressure} from './journeys.js'
const $=q=>document.querySelector(q)
const {min,max,round,hypot,PI}=Math
const dist=(a,b)=>round(hypot(a.x-b.x,a.z-b.z))
function element(tag,value){
 const e=document.createElement(tag)
 if(value!==undefined)e.textContent=value
 return e
}
// Project north (+X) upwards and east (+Z) rightwards, as on the HUD compass.
export function drawMap(canvas,p,home,goals,huts,areas){
 const ctx=canvas.getContext('2d')
 const all=[p,home,...goals],xs=all.map(a=>a.x),zs=all.map(a=>a.z)
 const cx=(min(...xs)+max(...xs))/2,cz=(min(...zs)+max(...zs))/2
 const scale=min(3,330/(max(...xs)-min(...xs)),702/(max(...zs)-min(...zs)))
 const u=a=>400+(a.z-cz)*scale,v=a=>203-(a.x-cx)*scale
 const map=element('canvas')
 map.width=200;map.height=102
 const brush=map.getContext('2d'),image=brush.createImageData(200,102)
 for(let row=0;row<102;row++){
  let last=0
  for(let col=0;col<200;col++){
   const x=cx+(203-row*4)/scale,z=cz+(col*4-400)/scale
   const h=elevation(x,z),d=bankDistance(x,z),i=4*(row*200+col)
   const ink=h*4+min(18,(h-last)*13)+hash(col,row,62)%9
   const contour=col&&Math.floor(last/2)!==Math.floor(h/2)?11:0
   const tone=ink-contour
   image.data[i]=d<0?43:43+tone*1.17
   image.data[i+1]=d<0?112:70+tone*.95
   image.data[i+2]=d<0?120:57+tone*.62
   image.data[i+3]=255
   last=h
  }
 }
 brush.putImageData(image,0,0)
 ctx.drawImage(map,0,0,800,408)
 ctx.strokeStyle='#ffedbd26';ctx.lineWidth=1;ctx.beginPath()
 for(let n=0;n<800;n+=80){ctx.moveTo(n,0);ctx.lineTo(n,406);ctx.moveTo(0,n);ctx.lineTo(800,n)}
 ctx.stroke()
 function dot(q,size,fill,line){
  ctx.beginPath();ctx.arc(u(q),v(q),size,0,2*PI)
  ctx.fillStyle=fill;ctx.fill();ctx.strokeStyle=line;ctx.stroke()
 }
 ctx.lineWidth=3
 for(const a of areas)if(a.load>=1.65)dot(a,38*scale,'#ef844b30','#f4975d')
 ctx.setLineDash([6,9]);ctx.strokeStyle='#ffe2a785';ctx.beginPath()
 for(const q of goals){ctx.moveTo(u(p),v(p));ctx.lineTo(u(q),v(q))}
 ctx.stroke();ctx.setLineDash([])
 function arrow(q,yaw,color,path){
  ctx.save();ctx.translate(u(q),v(q));ctx.rotate(-yaw)
  ctx.beginPath()
  for(const [x,y] of path)ctx.lineTo(x,y)
  ctx.closePath();ctx.fillStyle=color;ctx.fill();ctx.strokeStyle='#10231d';ctx.stroke();ctx.restore()
 }
 for(const a of huts)dot(a,9,'#b3e8cb','#17372f')
 arrow(home,0,'#ffcb71',[[0,-15],[12,0],[0,15],[-12,0]])
 ctx.textAlign='center';ctx.textBaseline='middle';ctx.font='bold 24px system-ui'
 goals.forEach((q,i)=>{
  dot(q,20,'#ffe2a4','#273025')
  ctx.fillStyle='#212516';ctx.fillText(String(i+1),u(q),v(q)+1)
 })
 arrow(p,p.yaw,'#fffdf1',[[0,-20],[14,15],[0,9],[-14,15]])
 ctx.fillStyle='#fff4d6';ctx.fillText('С',25,27)
 const m=scale>=1.4?25:scale>=.6?50:100
 ctx.font='20px system-ui';ctx.textAlign='left'
 ctx.fillRect(22,380,m*scale,3);ctx.fillText(m+' м',22,363)
 return goals.map(q=>[u(q),v(q)])
}
export function fieldBook(g,p,s,book,save){
 const j=g.journeys,t=j.atlas
 const pages=['family','trips','skills']
 function resume(){save();book.close()}
 function track(){
  j.track()
  if(book.open)resume()
 }
 function pathButton(title,detail,run){
  const b=element('button')
  b.append(element('strong',title),element('small',detail))
  b.onclick=run
  return b
 }
 function showRoutes(){
  const q=t.trip,huts=j.huts()
  const list=$('#destinations'),rows=[]
  const options=q?[q]:j.options()
  const goals=q?[j.route(q)[1]]:options
  const total=Object.values(t.counts).reduce((a,b)=>a+b,0)
  $('#tripStats').textContent='Завершено за весь род · '+total+'　 Стоянки · '+huts.length
  const map=$('#atlas')
  const pins=drawMap(map,p,q?.origin||j.home(),goals,huts,t.areas)
  map.onclick=e=>{
   const r=map.getBoundingClientRect()
   const x=(e.clientX-r.left)*800/r.width,y=(e.clientY-r.top)*406/r.height
   const i=pins.findIndex(([u,v])=>hypot(x-u,y-v)<40)
   if(i<0)return
   if(q){j.navigate(null);resume()}
   else if(j.start(options[i]))resume()
  }
  if(q){
   const [label,target]=j.route(q)
   rows.push(pathButton(trails[q.kind].name+' · '+dist(p,target)+' м',label+' · '+bounty(q),()=>{
    j.navigate(null);resume()
   }))
   const cancel=element('button','Отменить поход')
   cancel.id='cancelTrip';cancel.onclick=()=>{j.cancel();save();showRoutes()}
   rows.push(cancel)
  }else{
   options.forEach((a,i)=>{
    const d=trails[a.kind]
    const b=pathButton((i+1)+'　'+d.name+' · '+dist(p,a)+' м',d.hint,()=>{
     if(j.start(a))resume()
    })
    b.append(element('span',bounty(a)+' · '+skills[d.skill][0]+' +20'))
    b.disabled=!!(s.sleeping||s.lost||g.life.alert)
    rows.push(b)
   })
   if(g.life.alert)rows.unshift(element('p','Сначала разберитесь с угрозой.'))
  }
  list.replaceChildren(...rows)
  $('#outposts').replaceChildren(...huts.map((a,i)=>pathButton('Стоянка '+(i+1)+' · '+dist(p,a.work)+' м',
   'Еда '+Math.ceil(a.food||0)+'% · '+(j.waypoint===a?'Убрать метку':'Показать путь'),()=>{
    j.navigate(j.waypoint===a?null:a);resume()
   })))
 }
 function showSkills(){
  $('#skillList').replaceChildren(...Object.entries(skills).map(([key,[name,hint,effect]])=>{
   const row=element('div'),n=j.levels[key],points=Math.floor(j.practice[key])
   const bar=element('progress')
   bar.max=n===5?1:thresholds[n+1]-thresholds[n]
   bar.value=n===5?1:points-thresholds[n]
   bar.setAttribute('aria-label',name)
   row.append(element('b',name+' · '+n+'/5'),element('span',n===5?'Освоено':points+' / '+thresholds[n+1]),bar,
    element('small',n?effect(n):'Далее · '+effect(1)),element('small',hint))
   return row
  }))
  $('#followScent').textContent=j.tracking?'Отключить обоняние':'Включить обоняние'
  $('#followScent').onclick=track
  const health=fish=>['много','осталось немного','мало'][min(2,Math.floor(pressure(t.areas,p,fish)/1.65))]
  $('#localGame').textContent='Дичи здесь '+health(false)+', рыбы '+health(true)+'. Частая охота отпугивает зверей. Смените место и дайте угодьям восстановиться.'
 }
 function select(page){
  pages.forEach(id=>{
   $('#'+id+'Page').hidden=page!==id
   $('#'+id+'Tab').setAttribute('aria-pressed',String(page===id))
  })
  $('#bookTitle').textContent={family:'Медвежий род',trips:'Карта угодий',skills:'Навыки медведя'}[page]
  if(page==='trips')showRoutes()
  if(page==='skills')showSkills()
  book.scrollTop=0
 }
 for(const id of pages)$('#'+id+'Tab').onclick=()=>select(id)
 return {select,track}
}
