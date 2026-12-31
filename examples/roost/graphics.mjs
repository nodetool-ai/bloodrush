// Vector graphics are rasterized at load time. Pure red is a spot colour
// that the shader replaces with the selected team paint.
const paper = '#fff9e9', ink = '#11131a', steel = '#434855', team = '#ff0000', citrus = '#ffcf24';
export const numbers = ['07','12','26','43','88'];
const canvas = (w, h) => {
  const c = document.createElement('canvas');
  c.width = w; c.height = h;
  return c.getContext('2d', {alpha:false});
};
function rect(ctx, color, x, y, w, h) {
  ctx.fillStyle = color;
  ctx.fillRect(x,y,w,h);
}
function slash(c, color, x, width, lean, h = c.canvas.height) {
  c.beginPath();
  c.moveTo(x,0); c.lineTo(x+width,0);
  c.lineTo(x+width+lean,h); c.lineTo(x+lean,h);
  c.fillStyle=color;
  c.fill();
}
function text(c, str, color, x, y, w, h, slope = .21, bold = .055) {
  c.save();
  c.font='900 100px Arial, "Liberation Sans", sans-serif';
  c.textAlign='center'; c.textBaseline='alphabetic';
  const unit = c.measureText(str).width;
  c.translate(x,y);
  c.transform(1,0,-slope,1,0,0);
  c.scale(w/unit,h/70);
  c.fillStyle=color; c.strokeStyle=color; c.lineWidth=bold*100;
  c.lineJoin='round';
  c.strokeText(str,0,35);
  c.fillText(str,0,35);
  c.restore();
}
function stripes(c, color, x, y, w, h, n, gap = 3) {
  c.save();
  c.translate(x,y);
  for(let i=0;i<n;i++) slash(c,color,i*(w+gap),w,-h*.35,h);
  c.restore();
}

export function printLayers() {
  const layers=[];
  function layer(fill) {
    const c=canvas(512,128);
    rect(c,fill,0,0,512,128);
    layers.push(c.canvas);
    return c;
  }
  let c=layer(ink);
  text(c,'ROOST',paper,255,65,425,87);
  function wing(number) {
    const wing=layer(ink);
    slash(wing,team,-20,172,-53); slash(wing,paper,138,20,-53);
    slash(wing,team,431,140,-54);
    text(wing,number,paper,270,65,210,90,.2);
  }
  wing(numbers[0]);
  c=layer(paper);
  text(c,'APEX',ink,255,65,409,82);
  c=layer('#252732');
  slash(c,'#ee4420',0,147,-35);
  slash(c,citrus,133,8,-35);
  text(c,'4S',paper,61,57,84,66);
  text(c,'18.5 Wh / cell',ink,57,109,91,11,0,.01);
  text(c,'5000',paper,275,51,202,56);
  text(c,'mAh',citrus,430,67,81,24);
  text(c,'14.8 V   //   LiPo     80C    HIGH DISCHARGE',paper,315,106,354,15,.07,.009);
  c=layer(ink); slash(c,'#ef4a1d',170,245,-50);
  text(c,'2050',paper,257,62,174,70);
  text(c,'KV',paper,444,62,65,39);
  text(c,'X8',paper,70,62,81,49);
  c=layer('#342f37');
  text(c,'RX     2.4  GHz',paper,253,66,424,53);
  // Start bridge, floodlit barriers and flags.
  c=layer(ink);
  slash(c,'#fa491e',381,193,-71);
  stripes(c,'#fa491e',22,0,29,128,3,7);
  text(c,'ROOST',paper,230,62,242,65);
  text(c,'RC',ink,431,62,113,65);
  c=layer('#ff5617');
  for(let j=0;j<4;j++) {
    c.save(); c.translate(j*125,0);
    slash(c,ink,18,42,55,64);
    c.translate(0,64); slash(c,ink,73,42,-55,64); c.restore();
  }
  c=layer('#f6f5eb');
  text(c,'VECTOR',ink,245,65,395,79);
  slash(c,'#fd4e23',463,23,-42);
  c=layer(ink);
  text(c,'BLOODRUSH','#ff263c',246,67,411,61,.19,.04);
  slash(c,'#fc4317',480,25,-42);
  c=layer('#f3ece0');
  for(let j=0;j<4;j++) for(let i=0;i<16;i++)
    if((i+j)%2===0) rect(c,ink,i*32,j*32,32,32);
  c=layer(ink);
  text(c,'START',paper,251,64,395,76);
  c=layer('#ff4819');
  text(c,'1:8',ink,250,65,222,77);
  c=layer('#fdce29');
  text(c,'VOLT   RC',ink,250,65,421,73);
  // One strip of lettering wraps around the tyre.
  c=layer('#282728');
  for(let j=0;j<2;j++) {
    text(c,'SCORCH','#b8b2a1',93+j*256,64,98,61,.032,.031);
    text(c,'R8','#989486',165+j*256,64,19,51,.031,.048);
    for(let i=0;i<5;i++) rect(c,'#565452',198+j*256+6*i,25,2.7,79);
    rect(c,'#ddd29e',18+j*256,36,6,56);
  }
  // Layers 15..26 store a wing, side and roof per rival. Distant cars
  // do not need a full 2048 px atlas to carry distinct race numbers.
  for(const number of numbers.slice(1)) {
    wing(number);
    const art=bodyArt(number,.25);
    layer(ink).drawImage(art,0,0);
    layer(ink).drawImage(art,0,-128);
  }
  return layers;
}

export function bodyArt(number=numbers[0],scale=1) {
  const c=canvas(2048*scale,1024*scale);
  c.scale(scale,scale);
  // Lower half of the composite is a top-down decal, upper half a side pod.
  rect(c,team,0,0,2048,1024);
  slash(c,ink,-120,550,-282,512);
  slash(c,paper,438,21,-273,512);
  slash(c,paper,491,73,-285,512);
  slash(c,ink,583,16,-285,512);
  slash(c,ink,1430,1051,-372,512);
  slash(c,paper,1356,48,-372,512);
  slash(c,paper,1527,518,-333,512);
  slash(c,team,1914,23,-333,512);
  stripes(c,ink,951,59,12,68,6,7);
  text(c,'ROOST',ink,841,265,639,149,.29);
  text(c,'R A C I N G',paper,719,406,406,32,.21,.022);
  text(c,number,ink,1573,229,316,203,.34);
  text(c,'4 W D',paper,883,101,132,27,.21,.025);
  c.save();
  c.translate(1024,768); c.scale(1,-1); c.rotate(Math.PI*.5); c.translate(-256,-1024);
  // Local coordinates here are 512 across, 2048 along the centreline.
  for(let j=0;j<2;j++) {
    c.save();
    if(j===1) { c.translate(512,0); c.scale(-1,1); }
    c.beginPath();
    for(const [x,y] of [[-5,58],[273,0],[89,713],[57,908],[83,1380],[190,1792],[72,1941],[-5,1476]]) c.lineTo(x,y);
    c.fillStyle=ink; c.fill();
    c.beginPath();
    for(const [x,y] of [[313,0],[83,867],[89,710],[298,0]]) c.lineTo(x,y);
    c.fillStyle=paper; c.fill();
    c.beginPath();
    for(const [x,y] of [[-2,945],[77,1234],[186,1743],[116,1609]]) c.lineTo(x,y);
    c.fillStyle=paper; c.fill();
    c.restore();
  }
  rect(c,ink,163,940,186,428);
  rect(c,paper,167,950,178,406);
  text(c,number,ink,255,1155,140,246,.05);
  text(c,'R O O S T',ink,254,988,133,34,.04,.034);
  rect(c,ink,188,1289,137,19);
  stripes(c,paper,194,1289,6,19,9,10);
  text(c,'RC',paper,256,434,103,101,.05);
  c.restore();
  return c.canvas;
}
