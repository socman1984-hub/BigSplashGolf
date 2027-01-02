import fs from 'node:fs';
const { buildCourse } = await import('../../lib/builder.js');
console.log(await buildCourse({osmType:'way',osmId:41502582,location:'Cincinnati, Ohio',layout:JSON.parse(fs.readFileSync('layout.json'))},(m)=>m&&console.log(m)));
