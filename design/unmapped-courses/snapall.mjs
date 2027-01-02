import fs from 'node:fs';
const { readPhoto, snapOutline } = await import('../../lib/photoedge.js');
const m=JSON.parse(fs.readFileSync('photo.json')), ph=readPhoto({w:m.w,h:m.h,rgb:fs.readFileSync('photo.rgb')}), L=JSON.parse(fs.readFileSync('marks.json'));
const R={green:2.6,fairway:5,tee:2,bunker:2.4}, low=[];
const S=(k,n,p)=>{const r=snapOutline(ph,p,{px:m.px,reach:R[k],step:k==='fairway'?2.4:1.2,sand:k==='bunker'}); if(r.sure<.7) low.push(`${n} ${k} ${r.sure}`); return r;};
for(const h of L){ h.green=S('green',h.number,h.green); for(const k of ['fairway','tee','bunker']) h[k]=h[k].map(p=>S(k,h.number,p)); }
fs.writeFileSync('snapped.json',JSON.stringify(L)); console.log('less sure:',low.join(', '));
