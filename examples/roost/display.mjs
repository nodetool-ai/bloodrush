// Cut vinyl lettering for the wordmark, track names and instrument cluster.
// Coordinates are on a 64 by 96 grid, with 8 units between characters.
const glyphs = {
  A:'M0 96V16L16 0H48L64 16V96H44V60H20V96ZM20 17V43H44V17Z',
  B:'M0 96V0H51L64 13V38L54 47L64 57V83L51 96ZM20 17V39H43V17ZM20 56V79H43V56Z',
  C:'M64 63V81L49 96H15L0 81V15L15 0H49L64 15V33H43V18H21V78H43V63Z',
  D:'M0 96V0H47L64 17V79L47 96ZM21 18V78H38L43 73V23L38 18Z',
  E:'M0 96V0H62V18H21V38H56V56H21V78H62V96Z',
  F:'M0 96V0H62V18H21V39H54V57H21V96Z',
  G:'M64 80L48 96H16L0 80V16L16 0H49L64 15V30H43V18H21V78H44V58H32V41H64Z',
  H:'M0 96V0H21V38H43V0H64V96H43V57H21V96Z',
  I:'M0 0H21V96H0Z',
  J:'M0 62H21V78H42V0H63V80L47 96H15L0 81Z',
  K:'M0 96V0H21V39H25L44 0H66L42 47L67 96H43L25 57H21V96Z',
  L:'M0 0H21V77H59V96H0Z',
  M:'M0 96V0H24L41 40L58 0H82V96H62V38L47 75H35L20 38V96Z',
  N:'M0 96V0H20L45 53V0H65V96H45L20 44V96Z',
  O:'M0 15L15 0H49L64 15V81L49 96H15L0 81ZM21 18V78H43V18Z',
  P:'M0 96V0H50L64 14V47L50 61H21V96ZM21 18V43H43V18Z',
  Q:'M0 15L15 0H49L64 15V77L72 87L59 100L51 93L48 96H15L0 81ZM21 18V78H38L29 69L40 58L43 61V18Z',
  R:'M0 96V0H50L64 14V45L51 58L67 96H44L30 60H21V96ZM21 18V42H43V18Z',
  S:'M0 64H21V78H43V59L12 53L0 41V14L14 0H50L64 14V32H43V18H21V36L52 42L64 54V82L50 96H14L0 82Z',
  T:'M0 0H64V19H43V96H21V19H0Z',
  U:'M0 0H21V78H43V0H64V81L49 96H15L0 81Z',
  V:'M0 0H21L34 68L47 0H68L47 96H21Z',
  W:'M0 0H20L27 64L38 16H54L65 64L72 0H92L78 96H56L46 55L36 96H14Z',
  X:'M0 0H23L34 29L45 0H68L46 47L69 96H46L34 66L22 96H0L22 47Z',
  Y:'M0 0H22L34 38L46 0H68L44 60V96H23V60Z',
  Z:'M0 96V78L39 18H1V0H63V18L24 78H63V96Z',
  0:'M0 15L15 0H49L64 15V81L49 96H15L0 81ZM20 18V78H44V18Z',
  1:'M7 17L29 0H48V78H63V96H9V78H27V24L7 38Z',
  2:'M0 33V14L14 0H50L64 14V43L50 57L21 63V78H64V96H0V58L14 45L43 38V18H21V33Z',
  3:'M0 30V14L14 0H50L64 14V38L53 48L64 58V82L50 96H14L0 82V66H21V78H43V57H22V39H43V18H21V30Z',
  4:'M0 58L30 0H52V56H64V74H52V96H32V74H0ZM18 56H32V29Z',
  5:'M0 0H62V18H21V36H50L64 50V82L50 96H14L0 82V66H21V78H43V54H0Z',
  6:'M0 14L14 0H50L64 14V29H43V18H21V38H50L64 52V82L50 96H14L0 82ZM21 55V78H43V55Z',
  7:'M0 0H64V18L32 96H9L42 19H0Z',
  8:'M0 14L14 0H50L64 14V38L54 48L64 58V82L50 96H14L0 82V58L10 48L0 38ZM21 17V39H43V17ZM21 57V79H43V57Z',
  9:'M0 14L14 0H50L64 14V82L50 96H14L0 82V67H21V78H43V58H14L0 44ZM21 18V41H43V18Z',
  '/':'M0 96L28 0H43L15 96Z', '-':'M0 40H45V57H0Z',
  '.':'M0 77H20V96H0Z',
};
export function display(label, ratio=.85) {
  let x=0, contents='';
  for(const char of String(label).toUpperCase()){
    if(glyphs[char]) contents+='<path transform="translate('+x+')" d="'+glyphs[char]+'"/>';
    x+=({I:21,L:59,M:82,Q:72,V:68,W:92,X:68,Y:68,' ':26,'/':43,'-':45,'.':20}[char]||64)+8;
  }
  const width=x+8;
  return '<svg class="display" viewBox="0 0 '+width+' 96" width="'+(width*ratio/96)+'em" height="1em" preserveAspectRatio="none" fill="currentColor" fill-rule="evenodd" aria-label="'+label+'" role="img"><g transform="translate(16) skewX(-9)">'+contents+'</g></svg>';
}
const icons={
  back:'<path d="M20 12H4m7-7-7 7 7 7"/>',
  left:'<path d="m15 5-7 7 7 7"/>',
  right:'<path d="m9 5 7 7-7 7"/>',
  go:'<path stroke-width="3.3" stroke-linecap="square" d="m4 5 6 7-6 7m10-14 6 7-6 7"/>',
  play:'<path fill="currentColor" stroke="none" d="m5 3 16 9-16 9Z"/>',
  pause:'<path stroke-width="4" stroke-linecap="square" d="M7 5v14m10-14v14"/>',
  close:'<path d="m5 5 14 14m0-14L5 19"/>',
  reset:'<path d="M4 10a8.6 8.6 0 1 1 1.8 7M4 4v6h6"/>',
  sound:'<path d="M3 9h4l5-5v16l-5-5H3zM16 9q3 3 0 6m3-9q6 6 0 12"/>',
  mute:'<path d="M3 9h4l5-5v16l-5-5H3zm13 1 5 5m0-5-5 5"/>',
  expand:'<path d="M9 4H4v5m11-5h5v5M4 15v5h5m6 0h5v-5"/>',
  collapse:'<path d="M4 9h5V4m11 5h-5V4M4 15h5v5m11-5h-5v5"/>',
  keys:'<rect x="2" y="5" width="20" height="14" rx="2"/><path d="M5 9h.1m3.3 0h.1m3.3 0h.1m3.3 0h.1m3.3 0h.1M5 12.2h.1m3.3 0h.1m3.3 0h.1m3.3 0h.1m3.3 0h.1M8 15.5h8"/>',
  camera:'<path d="M3 7h4l2-3h6l2 3h4v12H3Z"/><circle cx="12" cy="12.5" r="3.5"/>',
  body:'<path d="m2 12 10 5 10-5m-20 5 10 5 10-5M2 7l10 5 10-5-10-5Z"/>',
  wrench:'<path d="M20 4a6 6 0 0 0-8.5 7L3 19.5l1.5 1.5a2 2 0 0 0 2.8 0l8-8A6 6 0 0 0 22 6l-4.1 4L15 9l-1-2.5L18 3"/>',
  tune:'<path d="M3 6h7m4 0h7M3 12h2m4 0h12M3 18h11m4 0h3"/><circle cx="12" cy="6" r="2"/><circle cx="7" cy="12" r="2"/><circle cx="16" cy="18" r="2"/>',
  data:'<path d="M2 12h4l3-7 5 15 3-8h5"/>',
  steer:'<circle cx="12" cy="12" r="9"/><circle cx="12" cy="12" r="2"/><path d="m3 10 7 2m4 0 7-2m-9 4v7"/>',
  rotate:'<path d="M11 6C6 6 2 8 2 12s4 6 10 6 10-2 10-6c0-2-2-4-4-5M8 3l4 3-4 3"/>',
  clock:'<circle cx="12" cy="14" r="8"/><path d="M12 14l3-4M9 2h6m-3 0v4m6 2 2-2"/>',
  flag:'<path d="M5 21V4c6-4 9 4 15 0v10c-6 4-9-4-15 0"/>',
  step:'<path d="m5 5 10 7-10 7ZM19 5v14"/>',
  minus:'<path d="M5 12h14"/>',
  plus:'<path d="M5 12h14M12 5v14"/>',
};
export function icon(name, size=20) {
  return '<svg aria-hidden="true" width="'+size+'" height="'+size+'" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.85" stroke-linecap="round" stroke-linejoin="round">'+icons[name]+'</svg>';
}
export function flagLogo(){
  return '<span class="brand" aria-label="Roost RC"><i class="blades"></i>'+display('ROOST',1.06)+'<b>'+display('RC',1.06)+'</b></span>';
}
