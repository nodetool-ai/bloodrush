import {record, wheel, SUBSTEPS} from './racing.mjs';

// Find substantial flights, ignoring hops over individual grains and any
// recovery. Use the player's extra samples to find first contact to 1/480 s.
export function landings(game, tape, driver) {
  const events=[];
  for(let i=1;i<tape.length;i++) {
    const a=record(tape[i-1],driver), b=record(tape[i],driver);
    if(a[32]<.085 || !b[46] || b[42]!==a[42])continue;
    let at=i;
    if(driver===0){
      for(let j=1;j<SUBSTEPS;j++){
        const frame=game.exposure(tape,i-1+j/SUBSTEPS);
        if(record(frame)[46]){at=i-1+j/SUBSTEPS;break;}
      }
    }
    events.push(at);
  }
  return events;
}

// Two seconds of rolling history while driving, half a second either
// side of a replay cursor in a one-second window. Rivals store 60 Hz.
export function trace(game, tape, driver, seek, load, selected=-1) {
  const replay=seek!=null;
  const stride=driver?1:SUBSTEPS;
  const count=(replay?60:120)*stride;
  const end=(tape.length-1)*stride;
  const cursor=replay?Math.floor(seek*stride):end;
  const start=replay?Math.max(0,Math.min(end-count,cursor-count/2)):end-count;
  const lines=Array.from({length:4},()=>new Float32Array(count+1));
  const first=Math.max(0,-start), last=Math.min(count,end-start);
  let peak=-1,at=0,limit=0;
  for(let j=first;j<=last;j++){
    const car=game.carAt(tape,(start+j)/stride,driver);
    for(let i=0;i<4;i++){
      const v=wheel(car,i)[load?6:0]*(load?1:1000);
      lines[i][j]=v;
      limit=Math.max(limit,v);
      if((selected<0 || selected===i) && v>peak){
        peak=v;
        at=(start+j)/stride;
      }
    }
  }
  const max=load?Math.max(20,Math.ceil(limit/10)*10):46;
  return {lines,first,last,count,max,peak,at,cursor:cursor-start};
}
