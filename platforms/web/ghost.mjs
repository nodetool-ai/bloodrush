import {record, GHOST_WORDS as WORDS} from './racing.mjs';

// Keep the compact pose format compatible with existing browser saves.
const MAX_TICKS=5400;
export function lapTape(game,tape,ticks) {
  if(!Number.isInteger(ticks)||ticks<1||ticks>MAX_TICKS||ticks>=tape.length)return null;
  const bytes=new Int16Array(WORDS*(ticks+1));
  for(let i=0;i<=ticks;i++){
    const car=record(tape[tape.length-1-ticks+i]);
    if(!game.packGhost(car,bytes.subarray(i*WORDS,(i+1)*WORDS)))return null;
  }
  return bytes;
}
export function encodeLap(lap) {
  const view=new Uint8Array(lap.buffer,lap.byteOffset,lap.byteLength);
  let str='';
  for(let i=0;i<view.length;i+=16384)str+=String.fromCharCode(...view.subarray(i,i+16384));
  return btoa(str);
}
export function decodeLap(str,best) {
  if(typeof str!=='string'||!Number.isInteger(best)||best<1||best>MAX_TICKS||str.length!==4*Math.ceil(WORDS*2*(best+1)/3))return null;
  try {
    const raw=atob(str);
    if(raw.length!==WORDS*2*(best+1))return null;
    return new Int16Array(Uint8Array.from(raw,c=>c.charCodeAt(0)).buffer);
  } catch{return null;}
}
export function ghostCar(game,lap,frame,clearance=.44) {
  const p=record(frame), t=Math.floor(frame[0]-p[37]);
  if(!lap||frame[1]>0||t<0||t*WORDS>=lap.length)return null;
  const car=game.unpackGhost(lap.subarray(t*WORDS,(t+1)*WORDS));
  if(!car||Math.hypot(car[0]-p[0],car[1]-p[1],car[2]-p[2])<clearance)return null;
  return car;
}
