import {readFileSync as read, writeFileSync as write} from 'node:fs'
const site=file=>read(new URL('./docs/'+file,import.meta.url),'utf8')
const image=file=>'data:image/webp;base64,'+read(new URL('./docs/'+file+'.webp',import.meta.url)).toString('base64')
const modules=['three.core.min.js','three.module.min.js','world.js','journeys.js','actions.js','den.js','seasons.js','bear.js','tracks.js','forest.js','lens.js','fauna.js','landmarks.js','wildlife.js','events.js','dynasty.js','family.js','atlas.js','journal.js','building.js','shelters.js','village.js','construction.js','main.js'].map(file=>[file,site(file)])
let html=site('index.html').replace('<link rel="preload" href="./forest.webp" as="image">','')
.replace('<link rel="stylesheet" href="./style.css">',()=>'<style>'+site('style.css').replace("url('./forest.webp') center/cover",'#121810')+'</style>')
.replace('<script type="module" src="./main.js"></script>',()=>`<!-- ${site('three-LICENSE.txt')} -->
<script type="module">
const images=${JSON.stringify({wood:image('wood'),moss:image('moss'),foliage:image('foliage'),coat:image('coat'),bark:image('bark'),carpet:image('carpet'),botany:image('botany'),velvet:image('velvet'),riverbed:image('riverbed')})}
const urls={}
for(let [file,code] of ${JSON.stringify(modules).replace(/<\//g,'<\\/')}){
 for(let key of Object.keys(urls))code=code.replaceAll('./'+key,urls[key])
 if(file==='forest.js')code='const images='+JSON.stringify(images)+';'+code.replace("'./'+x+'.webp'","images[x]")
 if(file==='actions.js')code=code.replace('./actions.wav','data:audio/wav;base64,${read(new URL('./docs/actions.wav',import.meta.url)).toString('base64')}')
 if(file==='main.js')code=code.replace('./coat.webp',images.coat)
 urls[file]=URL.createObjectURL(new Blob([code],{type:'text/javascript'}))
}
await import(urls['main.js'])
</script>`)
write(new URL('Taiga-Game.html',import.meta.url),html)
