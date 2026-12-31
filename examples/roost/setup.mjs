// Label, display unit, minimum, maximum, step and stock setting.
export const settings=[
  ['Spring rate','N/m',270,680,5,440],
  ['Bump damping','N·s/m',6,32,1,16],
  ['Rebound','N·s/m',8,48,1,24],
  ['Anti-roll bar','N/m',0,220,4,84],
  ['Final drive', '∶1',8,13.2,.1,10.2],
  ['Front torque','%',25,65,1,46],
  ['Diff coupling','mN·m·s',0,26,1,9],
  ['Traction control','%',0,100,2,78],
  ['Camber','°',0,6,.25,2],
];
export const factory=settings.map(s=>s[5]);

// Convert the UI's percentages and milli-newton metres to solver units.
export function solverSetup([spring,bump,rebound,bar,reduction,front,lock,tc,camber]){
  return [spring,bump,rebound,bar,reduction,front/100,lock/1000,tc/100,camber];
}
