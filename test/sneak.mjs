// Proves that each area can be finished unseen: searches, best first, over short
// moves for a way to the boss with no alert and no damage. Slower than the
// other tests, so it is separate: npm run test:sneak, or node test/sneak.mjs 3
// for just the area with that number, counting from 0.
import { execFile } from 'node:child_process';
import { AREAS, Game } from './game.mjs';

if (process.argv[2] === undefined) {
  const run = (a) => new Promise((done) => execFile(process.execPath, [process.argv[1], a], (e, out) => { process.stdout.write(out); done(!!e); }));
  let failed = 0;
  for (let a = 0; a < AREAS - 1; a += 4) failed += (await Promise.all([0, 1, 2, 3].map((i) => run(a + i)))).filter(Boolean).length;
  process.exit(failed ? 1 : 0);
}
const R=7,L=6,A=0,B=1,D=5;
const area=+process.argv[2], limit=+(process.argv[3] || 90) * 1000, t0=Date.now();
const g=new Game({area});
const maxH=g.hearts;
const save=()=>({s:g.nes.toJSON(),h:new Set(g.held)}), load=(q)=>{g.nes.fromJSON(q.s);g.held=new Set(q.h);};
const seq=(...p)=>()=>{for(const [n,...b] of p){for(let i=0;i<n;i++){g.hold(...b);g.run(1);if(bad())return false;}}return true;};
const bad=()=>g.byte('alert')||g.byte('state')||g.hearts<maxH||g.byte('in_scene');

const why={};
const ahead=()=>{let b=null;for(let i=0;i<8;i++){const q=g.guard(i);if(q.state!==1)continue;const d=q.x-g.word('px');if(d>-60&&d<220&&Math.abs(q.y-g.word('py'))<100&&(!b||Math.abs(d)<Math.abs(b.d)))b={...q,d,i,m:g.at('guard_mood',i)};}return b;};
const sig=()=>{const q=ahead();return q?`${q.i},${q.right},${q.m}`:'';};
const until=(max,held,stop)=>()=>{const s0=sig();for(let i=0;i<max;i++){g.hold(...held);g.run(1);if(bad())return false;if(stop?stop(s0):sig()!==s0)return true;}return true;};
const stalk=()=>{ // walk up behind the nearest guard or mouse/reindeer ahead and take him down
  for(let i=0;i<150;i++){const q=ahead();const x=g.word('px');
    let grab=[0,1,2,3].some(k=>g.at('foe_grab',k));
    if(q&&q.right&&q.d>0&&q.d<28&&q.y===g.word('py')&&g.byte('grounded'))grab=true;
    if(grab){g.hold();g.run(1);g.hold(B);g.run(2);g.hold();g.run(20);return !bad();}
    g.hold(...(Math.abs(g.word('vel_x'))<16?[R]:[]));g.run(1);if(bad())return false;}
  return true;};
const edge=()=>{ // run to the next ledge or wall, and clear it with a full jump
  for(let i=0;i<70;i++){const x=g.word('px'),r=g.word('py')>>4;
    if(g.byte('grounded')&&(!g.solid((x+15)>>4,r+1)||g.solid((x+22)>>4,r))){for(let k=0;k<90;k++){g.hold(R,...(k<30?[A]:[]));g.run(1);if(bad())return false;if(k>8&&g.byte('grounded'))break;}return true;}
    g.hold(R);g.run(1);if(bad())return false;}
  return false;};
const runup=()=>{for(let i=0;i<34;i++){g.hold(L);g.run(1);if(bad())return false;}return edge();};
const nearJet=()=>{const a=g.byte('area');for(let i=0;i<g.at('area_jets',a);i++)if(Math.abs(g.at('jet_cols',a*3+i)*16-g.word('px'))<70)return (g.byte('frame')&127)>>4;return '';};
const moves={ edge, runup, run:seq([20,R]), jump:seq([34,R,A],[12,R]), hop:seq([10,R,A],[22,R]), stalk, soft:()=>{for(let i=0;i<40;i++){g.hold(...(g.word('vel_x')<15?[R]:[]));g.run(1);if(bad())return false;}return true;},
 creep:until(90,[D,R]), box:until(260,[D]), wait:until(200,[]), stop:seq([10]), back:seq([24,L]), jumpback:seq([34,L,A],[14,L]) };
const pref=Object.keys(moves);
const seen=new Map(); let nodes=0;
const goal=()=>g.byte('in_scene');
const key=()=>{const gs=[];for(let i=0;i<8;i++){const q=g.guard(i);if(q.state===1&&Math.abs(q.x-g.word('px'))<150)gs.push(i,q.x>>5,q.right,g.at('guard_mood',i));}
 for(let i=0;i<4;i++){const f=g.foe(i);if(f.state&&Math.abs(f.x-g.word('px'))<170)gs.push('f',f.x>>5,f.state);}
 if(g.lights)gs.push(...[0,1,2].slice(0,g.lights).map(i=>g.light(i).x>>5));
 return [g.word('px')>>3,g.word('py')>>4,nearJet(),...gs].join();};
// Best first: farthest right, with a penalty for each state tried nearby.
const open=[{q:save(),x:g.word('px'),path:[],f:0}]; let best=0,answer=null; const visits={};
while(open.length&&Date.now()-t0<limit&&!answer){
  let bi=0,bs=-1e9; for(let i=0;i<open.length;i++){const o=open[i],c=o.x>>5,s=o.x-(visits[c]||0)*3-o.f/40; if(s>bs){bs=s;bi=i;}}
  const n=open.splice(bi,1)[0]; visits[n.x>>5]=(visits[n.x>>5]||0)+1; nodes++;
  for(const m of pref){ load(n.q); const x0=n.x; 
    const ok=moves[m]();
    if(g.byte('in_scene')&&!g.byte('alert')&&!g.byte('state')){answer=[...n.path,m];break;}
    if(!ok){if(x0>best-80){const w=`${m}@${g.word('px')>>4}${g.byte('state')?'dead':g.hearts<maxH?'hurt':'seen'}`;why[w]=(why[w]||0)+1;}continue;} const k=key(); if(seen.has(k))continue; seen.set(k,1);
    const x=g.word('px'); if(x>best)best=x; const len=(g.byte('frame')-0)&0?0:({box:100,wait:80,creep:70,stalk:60}[m]||30);
    open.push({q:save(),x,path:[...n.path,m],f:n.f+len});
  }
  if(open.length>1500)open.sort((a,b)=>b.x-a.x).splice(900);
}
const c={};(answer||[]).forEach(m=>c[m]=(c[m]||0)+1);
const top=Object.entries(why).filter(([k])=>Math.abs(+k.match(/@(\d+)/)[1]-(best>>4))<8).sort((a,b)=>b[1]-a[1]).slice(0,7).map(e=>e.join(':')).join(' ');
console.log(`area ${area+1}: ${answer?'SNEAKED THROUGH':'no way past col '+(best>>4)} nodes ${nodes} ${((Date.now()-t0)/1000).toFixed(0)}s`,JSON.stringify(c), answer?'':top);
process.exit(answer ? 0 : 1);
