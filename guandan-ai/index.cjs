"use strict";
const {readFileSync}=require("node:fs");
const {join}=require("node:path");
const {gunzipSync}=require("node:zlib");
const {createHash}=require("node:crypto");
const {makeSearch,searchLine,decodeModel}=require("./engine.cjs");
const digest="55432c6643a53558757904e1da260d970321008fb8bdc3fa1db861b2b244693c";
const fields=new Set(["seed","hand","first","level","history","exchanges","anti","ace_owner","people","past"]);
const integer=(n,min,max)=>Number.isSafeInteger(n)&&n>=min&&n<=max;
const array=(v,n)=>Array.isArray(v)&&v.length===n;
const card=c=>integer(c,0,53);
const seat=s=>integer(s,0,3);

function input(p){
  if(!p||typeof p!=="object"||Array.isArray(p)||Object.keys(p).some(k=>!fields.has(k)))
    throw TypeError("Unexpected option");
  const {first,level,seed,hand,history=[],exchanges=[],anti=[],ace_owner,people=1,past}=p;
  if(!seat(first)||!integer(level,2,14)||!integer(people,0,15)||
      (ace_owner!=null&&(!integer(ace_owner,0,1)||level!==14)))
    throw TypeError("Invalid seat, team or rank");
  if((hand===undefined)===(seed===undefined))throw TypeError("Supply either seed or hand");
  if(hand!==undefined){
    if(!Array.isArray(hand)||hand.length<1||hand.length>27||!hand.every(card))throw TypeError("Invalid hand");
  }else if(!integer(seed,0,Number.MAX_SAFE_INTEGER))throw TypeError("Invalid seed");
  if(!Array.isArray(history)||history.length>432||!history.every(m=>Array.isArray(m)&&m.length>=3&&m.length<=13&&
    integer(m[0],0,10)&&integer(m[1],0,16)&&integer(m[2],0,16)&&m.slice(3).every(card)))
    throw TypeError("Invalid history");
  if(!Array.isArray(exchanges)||exchanges.length>2||
     !exchanges.every(e=>array(e,4)&&seat(e[0])&&seat(e[1])&&card(e[2])&&card(e[3]))||
     !Array.isArray(anti)||anti.length>2||!anti.every(seat)||new Set(anti).size!==anti.length||
     (anti.length&&exchanges.length))throw TypeError("Invalid tribute");
  if(past!==undefined&&(!array(past,4)||!past.every(row=>array(row,12)&&row.every(n=>integer(n,0,1e9)))))
    throw TypeError("Invalid previous-deal observations");
  return searchLine({first,level,seed,hand,history,exchanges,anti,ace_owner,people,past});
}
async function createPlayer(){
  const data=gunzipSync(readFileSync(join(__dirname,"guandan.bin.gz")),{maxOutputLength:12000000});
  if(createHash("sha256").update(data).digest("hex")!==digest)throw Error("Unexpected model data");
  const {binary,files}=decodeModel(data.buffer.slice(data.byteOffset,data.byteOffset+data.byteLength));
  let engine=await makeSearch(binary,name=>files.get(name));
  return {choose(position){
    const line=input(position);
    if(!engine)throw Error("Create a new player after an engine error");
    try{return engine.choose(line);}
    catch(err){engine=null;throw Error("Invalid position or engine error",{cause:err});}
  }};
}
module.exports={createPlayer};
