// Bake every control and all static artwork. Runtime code only composites bitmaps.
const {chromium}=require('playwright'),{PNG}=require('pngjs'),sharp=require('sharp'),fs=require('fs');
const {headerFor} = require('./pack.cjs');
(async()=>{
const b=await chromium.launch(process.env.CHROME_BIN?{executablePath:process.env.CHROME_BIN}:{});
try {
const p=await b.newPage({viewport:{width:984,height:480},deviceScaleFactor:1});
await p.goto('file://'+__dirname+'/index.html');
await p.evaluate(()=>document.fonts.ready);
const data = {};
async function plate(name,x,y,width,height){
 const png=await sharp(await p.screenshot({clip:{x,y,width,height}})).png({palette:true,colours:256,dither:0}).toBuffer();
 const pixels=PNG.sync.read(png).data;
 const pal=new Map(),ids=[];
 for(let i=0;i<pixels.length;i+=4){
   const v=(pixels[i]>>3)<<11|(pixels[i+1]>>2)<<5|pixels[i+2]>>3;
   if(!pal.has(v))pal.set(v,pal.size);
   ids.push(pal.get(v));
 }
 data[name+'Pal']=[...pal.keys()];
 data[name]=ids;
}
await p.addStyleTag({content:`
time,article,section b,header:before{visibility:hidden}
.amount{color:transparent}.amount span{color:white}
#Sleep div button{color:transparent}#Sleep div svg{color:white}
#Sleep div button i,#Sleep div button:nth-child(2) svg{position:absolute;left:calc(664px + 44px)}
#Sleep div button i svg{position:static}
#Sleep div button:nth-child(2) svg{left:calc(664px + 48px)}
#Diapers aside small{visibility:hidden}
`});
for(const [i,name] of ['diaper','feed','sleep'].entries())await plate(name,i*332,0,320,480);
// The second feeding view uses the same header and navigation as the first.
await p.evaluate(()=>{
 const area=document.querySelector('#Feeding div');
 area.innerHTML=tile('🩷','Start left','blue')+tile('🩷','Start right','blue');
 document.querySelector('#Feeding aside button').innerHTML='<i>🍼</i>Bottle';
});
await plate('nursing',332,198,320,206);
await p.evaluate(()=>{
 const area=document.querySelector('#Feeding div');
 area.style.gridTemplateColumns='1fr 1fr';
 area.innerHTML='<button></button><button></button><button class="blue" style="grid-column:span 2">Finish &amp; save</button>';
 document.querySelector('#Feeding section').innerHTML='';
 document.querySelector('#Feeding aside button').innerHTML='Back';
});
await plate('timerControls',332,198,320,151);
await plate('priority',332,135,320,54);
await p.addStyleTag({content:'#Feeding aside button:after{display:none} #Feeding aside button:before{content:"‹";font-size:23px}'});
await plate('back',332,357,320,47);
await p.addStyleTag({content:'#Diapers aside button {background:linear-gradient(135deg,#6c420a,#452910);border-color:#ffc566;color:#ffdf96}'});
await p.evaluate(()=>document.querySelector('aside button').lastElementChild.previousSibling.textContent='Use cream');
await plate('cream',0,357,320,47);
for(const size of [15,20,34]){
 const {widths,alpha}=await p.evaluate(size=>{
  const c=document.createElement('canvas'); c.width=54;c.height=size+10;
  const ctx=c.getContext('2d');ctx.font='800 '+size+'px Manrope';
  const alpha=[],widths=[];
  for(let i=32;i<=126;i++){
   const ch=String.fromCharCode(i),w=Math.ceil(ctx.measureText(ch).width);
   widths.push(w);
   ctx.clearRect(0,0,54,c.height);ctx.fillText(ch,0,size+2);
   const d=ctx.getImageData(0,0,w,c.height).data;
   for(let j=3;j<d.length;j+=4)alpha.push(d[j]);
  }
  return {widths,alpha};
 },size);
 data['width'+size]=widths;
 data['alpha'+size]=alpha;
}
fs.writeFileSync(process.argv[2] || __dirname+'/../../include/night_assets.h',headerFor(data));
}finally{await b.close()}
})();
