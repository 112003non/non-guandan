"use strict";
const assert=require("node:assert/strict");
const {createPlayer}=require("./index.cjs");
async function check(){
  const player=await createPlayer();
  const board={first:0,level:2,history:[]};
  const hand=[0,1,2,2,4,6,8,10,11,15,16,18,22,23,27,30,32,33,37,39,42,43,44,45,45,46,49];
  const first=player.choose({...board,seed:19});
  assert.deepEqual(first,[6,12,0,32,33,37,39,42,43]);
  assert.deepEqual(player.choose({...board,hand}),first);
  // Includes a nontrivial lead and a decision after the first play.
  assert.deepEqual(player.choose({seed:17605003,level:5,first:3}),[7,3,0,0,1,3,4,5,5]);
  assert.deepEqual(player.choose({seed:328620128,level:4,first:1,history:[[5,10,0,19,22,24,29,33]]}),
                   [0,0,0]);
  assert.deepEqual(player.choose({seed:328620115,level:4,first:2}),[4,2,3,0,1,3,4,5]);
  // A simulated endgame where one search hits its limit. The player must stay usable.
  const ending={"level":14,"first":2,"hand":[30,34,36,42],"anti":[1,3],"ace_owner":0,history:[
    [7,5,0,12,14,15,9,10,11],[7,12,0,40,41,43,37,38,38],[0,0,0],[0,0,0],[8,6,0,16,18,19,49],[8,9,0,28,28,30,49],
    [0,0,0],[0,0,0],[0,0,0],[4,4,6,8,9,10,16,17],[4,11,2,37,39,39,2,3],[0,0,0],
    [0,0,0],[0,0,0],[6,5,0,13,14,8,11,6,7],[0,0,0],[0,0,0],[0,0,0],
    [1,6,0,18],[1,11,0,36],[1,12,0,42],[1,13,0,45],[0,0,0],[0,0,0],
    [8,2,0,0,1,1,3],[0,0,0],[0,0,0],[8,7,0,20,20,22,23],[0,0,0],[0,0,0],
    [0,0,0],[4,5,2,12,13,15,0,2],[8,3,0,4,4,5,7],[0,0,0],[0,0,0],[8,8,0,25,26,26,27],
    [0,0,0],[0,0,0],[0,0,0],[2,6,0,17,19],[2,7,0,21,23],[2,10,0,32,34],
    [2,14,0,48,50],[0,0,0],[0,0,0],[2,16,0,53,53],[0,0,0],[0,0,0],
    [0,0,0],[1,7,0,22],[1,12,0,40],[0,0,0],[0,0,0],[1,14,0,48],
    [8,13,0,44,45,46,47,47],[0,0,0],[0,0,0],[0,0,0],[1,7,0,21],[1,10,0,33],
    [0,0,0],[0,0,0],[0,0,0],[2,12,0,41,43],[2,13,0,44,46],[0,0,0],
    [0,0,0],[2,14,0,51,51],[0,0,0],[0,0,0],[8,10,0,32,33,35,35],[0,0,0],
    [0,0,0],[0,0,0],[2,9,0,29,31],[0,0,0],[0,0,0],[0,0,0]
  ]};
  assert.deepEqual(player.choose(ending),[1,9,0,30]);
  assert.deepEqual(player.choose({...board,seed:19}),first);
  assert.throws(()=>player.choose({...board,seed:19,hand}),TypeError);
  assert.throws(()=>player.choose({...board,seed:19,version:0}),TypeError);
  assert.throws(()=>player.choose({...board,seed:19,history:[[1,4,0,54]]}),TypeError);
  const response=player.choose({...board,seed:19,history:[first]});
  assert(response.length>=3&&response.every(Number.isSafeInteger));
  console.log("Relay OK");
}
check().catch(error=>{console.error(error);process.exitCode=1;});
