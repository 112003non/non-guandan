"use strict";
const {createPlayer}=require("./index.cjs");
const types=["Pass","Single","Pair","Triple","Full house","Straight","Three consecutive pairs","Two consecutive triples","Bomb","Straight flush","Four jokers"];
const format=c=>c>=52?["Low joker","High joker"][c-52]:"♠♥♣♦"[c%4]+["2","3","4","5","6","7","8","9","10","J","Q","K","A"][Math.floor(c/4)];

async function run(){
  const ai=await createPlayer();
  // An example opening deal. Reuse the returned action as public history.
  const position={seed:19,first:0,level:2,history:[]};
  for(let i=0;i<4;i++){
    const move=ai.choose(position);
    console.log(["South","East","North","West"][i],types[move[0]],move.slice(3).map(format).join(" "));
    position.history.push(move);
  }
}
run().catch(error=>{console.error(error.message);process.exitCode=1;});
