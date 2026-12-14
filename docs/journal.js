import {fieldBook} from './atlas.js'
import {incidents} from './events.js'
import {dist,save,reset,succeed,wintersText} from './dynasty.js'
const $=q=>document.querySelector(q)
function text(el,value){if(el.textContent!==value)el.textContent=value}
const effects={
 'Тихий год':'Соберите семью и сохраните её владения.',
 'Миграция стад':'Олени кочуют по лесу. Звери бегут быстрее. За рыбой отправляйтесь к водопаду.',
 'Засуха':'Сытость убывает быстрее, а добыча даёт меньше пищи.',
 'Ранний мороз':'Зимой расход сил возрастает. К спячке нужно больше еды.',
 'Неурожайный год':'Дичи меньше, и мясо даёт на 28% меньше сытости. Ловите лосося и пользуйтесь тайниками.'
}
export function journal(g,p,s,camp,controls){
 const l=g.life,book=$('#book'),needle=$('#needle'),button=$('#interact')
 const panel=$('#incident'),name=$('#eventName'),clock=$('#eventTime'),advice=$('#eventAdvice span'),arrow=$('#eventArrow')
 const swat=$('#swat'),swatLabel=$('#swat span')
 const touch=matchMedia('(any-pointer:coarse)').matches
 swat.onclick=()=>{controls.state.swat=true;swat.blur()}
 const wolfAlert=$('#wolfAlert'),viewer=$('#viewer')
 function warn(){
  const bite=g.bite,warning=g.warning?.wolf.attack?g.warning:null
  const result=g.fightResult?.until>p.clock?g.fightResult:null
  const show=!!(bite||warning||result)&&!s.sleeping&&!s.lost
  viewer.classList.toggle('bitten',!!bite&&show)
  viewer.classList.toggle('underAttack',show)
  wolfAlert.hidden=!show
  if(!show)return
  const prompt=g.guarding?'Ждите броска':!swat.hidden?(touch?'Ударьте или зарычите':'E · Удар   F · Рёв'):warning?.cub?'Защитите малыша!':'Уходите с пути!'
  text(wolfAlert,bite?bite.text:!warning?result.text:(warning.cub?'Волк атакует медвежонка':'Волк готовится к броску')+' · '+prompt)
 }
 function report(){
  const e=g.incident
  const hidden=!e||s.sleeping||s.lost
  if(panel.hidden!==hidden)panel.hidden=hidden
  if(hidden)return
  const k=e.kind,left=Math.ceil(e.duration-e.elapsed)
  if(panel.dataset.kind!==k)panel.dataset.kind=k
  text(name,incidents[k].name)
  text(clock,Math.floor(left/60)+':'+String(left%60).padStart(2,'0'))
  let note='',aim=null
  if(k==='salmon'){
   const d=Math.round(dist(p,g.stream))
   if(d>4){aim=g.stream;note='К реке · '+d+' м'}
   else note='Ловите рыбу на мелководье'
  }else if(k==='fire'){
   const margin=dist(p,g.fire)-g.fire.radius
   note=margin<2?'Уходите к воде!':'До огня · '+Math.ceil(margin)+' м'
  }else if(k==='flood'){
   note=(left<23?'Вода спадает':e.elapsed<20?'Вода растёт':'Высокая вода')+' · +'+Math.round(100*p.surge)+' см'
  }else{
   const count=e.wolves.filter(a=>!a.flee).length
   note=count?'Волков рядом · '+count:'Волки отступают'
  }
  arrow.toggleAttribute('hidden',!aim)
  if(aim)arrow.style.transform='rotate('+(Math.atan2(aim.z-p.z,aim.x-p.x)+p.yaw)+'rad)'
  text(advice,note)
 }
 const totals=field=>l.history.reduce((sum,a)=>sum+(a[field]||0),l[field]||0)
 let last=-1,ended=false,resume=false,switching=false
 const safe=()=>!p.climb&&!p.hunt&&(!p.working||!p.aligning)&&!s.sleeping&&!p.signal
 function store(){
  if(switching||!s.started&&!l.history.length||!safe()&&!s.lost)return
  g.storage=save(g.snapshot());last=p.clock;g.dirty=false
 }
 function reload(snapshot){
  switching=true
  if(snapshot&&!save(snapshot)){
   switching=false
   alert('Не удалось сохранить род. Разрешите хранение данных в браузере.')
   return
  }
  if(!snapshot)reset()
  location.reload()
 }
 function succession(container){
  container.replaceChildren()
  if(!l.grown)return
  l.cubs.forEach((name,i)=>{
   const b=document.createElement('button');b.textContent='Играть за '+({Искра:'Искру',Кедр:'Кедра',Гром:'Грома',Роса:'Росу'})[name]
   b.onclick=()=>{
    if(!s.lost&&!confirm('Передать берлогу и владения следующему поколению? Вернуться к прежнему герою будет нельзя.'))return
    reload(succeed(g.snapshot(),i))
   }
   container.append(b)
  })
 }
 function show(){
  store()
  text($('#generation'),'Поколение '+l.generation+'  /  '+l.name)
  text($('#subtitle'),g.stage+'  ·  Метки '+l.marks.length+'  ·  Добыча '+l.kills+'  ·  Защита '+l.repelled)
  text($('#years'),totals('winters'))
  text($('#familyKills'),totals('kills'))
  text($('#deeds'),totals('deeds'))
  text($('#questTitle'),g.objective||g.task)
  text($('#story'),g.detail)
  const items=[
   ['Уроки матери — дичь и рыба',l.age>=2],
   ['Найти пару в лесу',l.paired],
   ['Подготовить берлогу до зимы',camp.calendar.home],
   ['Встретить весну с медвежатами',l.born]
  ]
  if(l.born){
   items.push(['Накормить малышей дважды',l.feeds>=2],['Научить ловить рыбу',l.fished],
    ['Поплавать вместе',l.swam],['Показать, как лазать по деревьям',l.climbed],
    ['Защитить медвежат от волка',l.guarded],['Пережить зиму с малышами',l.winters>l.born])
  }
  items.push(['Вырастить наследников',l.grown])
  const village=l.settlement?.village
  items.push(['Дополнительно · защитить три метки',l.marks.length>=3&&l.repelled>0])
  $('#tasks').replaceChildren(...items.map(([name,done])=>{
   const li=document.createElement('li');li.textContent=name;li.classList.toggle('done',!!done);return li
  }))
  const event=incidents[g.incident?.kind]
  const records=[...(event?[event.name+'. '+event.tip]:[]),g.event+'. '+effects[g.event],'Для спячки нужно '+(s.sleepCost+6)+'% сытости.'+(s.insulation?' Тепло берлоги экономит '+s.insulation+'%.':''),
   ...(l.settlement?.lots.length?['Построено · '+l.settlement.lots.filter(a=>a.progress===1).length+'   /   В тайниках · '+Math.floor(l.settlement.lots.reduce((n,a)=>n+(a.food||0),0))+'%']:[]),
   ...(village?['Семейный запас · брёвна '+village.stock[0]+', ветки '+village.stock[1]+', трава '+village.stock[2]]:[]),
   ...l.logs,...l.history.slice().reverse().map(a=>a.name+' · зим '+a.winters+' · меток '+a.marks+' · добыча '+a.kills+' · дел года '+(a.deeds||0))]
  $('#tales').replaceChildren(...records.map(v=>{
   const li=document.createElement('li');li.textContent=v;return li
  }))
  succession($('#inherit'))
  text($('#saved'),!g.storage?'Хранилище недоступно':safe()?'Автосохранение в браузере':'Сохранение после действия')
 }
 const field=fieldBook(g,p,s,book,store)
 controls.state.expeditions=()=>toggle('trips')
 controls.state.track=field.track
 function toggle(page='family'){
  if(book.open){book.close();return}
  if(s.lost)return
  resume=!controls.state.paused
  if(resume)controls.pause()
  show();book.showModal();field.select(page)
 }
 book.onclose=()=>{if(resume&&!document.hidden)controls.pause();resume=false;$('#journal').blur()}
 $('#journal').onclick=()=>toggle();$('#shut').onclick=()=>book.close()
 book.onclick=e=>{if(e.target===book)book.close()}
 $('#fresh').onclick=()=>{if(confirm('Начать новый род? Текущая семья, берлога и история будут удалены.'))reload(null)}
 $('#restart').onclick=()=>{if(!l.grown||confirm('Начать заново без наследников?'))reload(null)}
 controls.state.journal=()=>toggle()
 const call=$('#familyCall')
 call.onclick=()=>{controls.state.interact='call';call.blur()}
 button.onclick=()=>{controls.state.interact=true;button.blur()}
 window.addEventListener('pagehide',store)
 document.addEventListener('visibilitychange',()=>{if(document.hidden)store()})
 return ()=>{
  if(s.lost&&!ended){
   ended=true;store()
   text($('#over h1'),s.reason||'Силы закончились')
   text($('#over p'),l.name+' · поколение '+l.generation+' · зим '+l.winters+' · добыча '+l.kills+'. '+
    (l.grown?'Выберите наследника, чтобы продолжить род.':s.reason?'Подготовьте берлогу до зимы.':'Самостоятельных наследников нет.'))
   succession($('#legacy'));$('#over').hidden=false
  }
  if(!ended&&s.started&&(g.dirty||p.clock-last>3))store()
  report()
  text($('#chapter'),g.title||'Журнал рода')
  text($('#age'),g.journeys.tracking&&!l.alert?'Обоняние · '+(touch?'журнал':'N выкл.'):g.journeys.atlas.trip&&!l.alert?'Экспедиция · '+(touch?'карта':'карта X'):'Поколение '+l.generation+' · '+wintersText(l.winters))
  const target=g.target,meters=target?Math.round(dist(p,target)):0
  text($('#objective'),g.task+(meters>0?' · '+meters+' м':''))
  needle.toggleAttribute('hidden',!meters)
  if(meters)needle.style.transform='rotate('+(Math.atan2(target.z-p.z,target.x-p.x)+p.yaw)+'rad)'
  const condition=g.dependents?'Силы малышей '+Math.ceil(l.care)+'%':l.alert?'Опасность':g.bonus?'Свои угодья · +14%':''
  text($('#condition'),[condition,g.event!=='Тихий год'?g.event:''].filter(Boolean).join(' · '))
  $('#lineage').classList.toggle('danger',!!l.alert||g.dependents&&l.care<32)
  button.hidden=!g.action||!!p.hunt||!!p.working||!!p.climb||!!p.carry||!!p.signal||s.sleeping
  call.hidden=!!(l.age>=2&&!l.paired||l.alert||s.lost||p.hunt||p.working||p.climb||p.carry||p.signal||s.sleeping)
  text(call,(l.following?'Отпустить':l.age<2?'Позвать маму':'Позвать семью')+(touch?'':' · H'))
  swat.hidden=!g.canSwat||button.hidden||s.lost
  text(swatLabel,g.guarding?'Наготове':touch?'Удар лапой':'Удар лапой · E')
  swat.classList.toggle('ready',!!g.guarding)
  warn()
  text(button,g.action+(matchMedia('(pointer:coarse)').matches?'':' · F'))
  text($('#goal'),g.stage+' · '+l.name)
 }
}
