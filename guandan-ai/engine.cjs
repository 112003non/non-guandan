"use strict";
// Relay inference runtime. One independent instance per worker.
function decodeModel(buffer){
  const d=new DataView(buffer), n=d.getUint32(0,true), files=new Map(), decoder=new TextDecoder();
  for(let pos=4+n;pos<buffer.byteLength;){
    const length=d.getUint8(pos), size=d.getUint32(pos+1,true);
    pos+=5;
    const name=decoder.decode(new Uint8Array(buffer,pos,length));
    pos+=length;
    if(!name||!size||files.has(name))throw Error("invalid parameter");
    files.set(name,new Uint8Array(buffer,pos,size));
    pos+=size;
  }
  if(files.size!==36)throw Error("incomplete model");
  return {binary:new Uint8Array(buffer,4,n),files};
}
// It can read only a set of named model bytes. There is no host file system.
async function makeSearch(binary, weights, measure=()=>performance.now()) {
  const encode=new TextEncoder(), decode=new TextDecoder();
  let api;
  const bytes=()=>new Uint8Array(api.memory.buffer);
  function cstring(ptr){
    const buf=bytes(), end=buf.indexOf(0,ptr);
    if(ptr<=0 || end<ptr || end-ptr>131072) throw Error("bad text");
    return decode.decode(buf.subarray(ptr,end));
  }
  function write(line){
    const ptr=api.buffer(), b=encode.encode(line);
    if(b.length>=65536)throw Error("oversized input");
    bytes().set(b,ptr);
    bytes()[ptr+b.length]=0;
  }
  function weight(name){
    const path=cstring(name), data=weights(path);
    if(!data)throw Error("unavailable weight "+path);
    write(path);
    const ptr=api.reserveWeight(data.byteLength);
    bytes().set(data,ptr);
  }
  const closed=()=>8;
  const wasi={
    environ_get:()=>0,
    environ_sizes_get:(n,size)=>{
      const d=new DataView(api.memory.buffer);
      d.setUint32(n,0,true); d.setUint32(size,0,true);
      return 0;
    },
    clock_time_get:(id,prec,ptr)=>{
      new DataView(api.memory.buffer).setBigUint64(ptr,BigInt(Math.round(measure()*1e6)),true);
      return 0;
    },
    fd_close:closed,fd_fdstat_get:closed,fd_prestat_get:closed,
    fd_prestat_dir_name:closed,fd_read:closed,fd_seek:closed,fd_write:closed,
    proc_exit:()=>{throw Error("engine stopped");}
  };
  const {instance}=await WebAssembly.instantiate(binary,{engine:{weight},wasi_snapshot_preview1:wasi});
  api=instance.exports;
  api._initialize();
  return {memory:()=>api.memory.buffer.byteLength,choose(line){
    write(line);
    const move=JSON.parse(cstring(api.choose()));
    if(!Array.isArray(move)||move.length<3||move.length>13||!move.every(Number.isSafeInteger))
      throw Error("invalid engine move");
    return move;
  }};
}

function searchLine({seed=0,level,first,history=[],hand,past,exchanges=[],anti=[],ace_owner,people=1}){
  const fields=[seed,level,first], head=exchanges.length?"exchange_":anti.length?"anti_":"";
  if(exchanges.length)fields.push(exchanges.length,...exchanges.flat());
  if(anti.length)fields.push(anti.reduce((n,p)=>n|(1<<p),0));
  fields.push(history.length);
  for(const [k,a,b,...cards] of history)fields.push(k,a,b,cards.length,...cards);
  if(hand)fields.push(hand.length,...hand);
  fields.push(...(past?past.flat():Array(48).fill(0)),ace_owner==null?0:1+ace_owner,people);
  if(!fields.every(n=>Number.isSafeInteger(n)&&n>=0))throw Error("invalid state");
  return head+(hand?"advise":"step")+" "+fields.join(" ");
}
if(typeof module!=="undefined")module.exports={decodeModel,makeSearch,searchLine};
