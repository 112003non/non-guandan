"use strict";
// Compiles this folder with Zig 0.14.1 and puts the result into ../guandan-ai/guandan.bin.gz next to the existing parameters.
// Usage: node build.cjs [path to zig]
const {execFileSync}=require("node:child_process"),{readdirSync,readFileSync,writeFileSync,mkdtempSync,rmSync}=require("node:fs");
const {join}=require("node:path"),{tmpdir}=require("node:os"),{gzipSync,gunzipSync}=require("node:zlib"),{createHash}=require("node:crypto");
const zig=process.argv[2]||"zig",pack=join(__dirname,"../guandan-ai"),work=mkdtempSync(join(tmpdir(),"relay-"));
const sha=data=>createHash("sha256").update(data).digest("hex");
const flags=["c++","-target","wasm32-wasi","-std=c++17","-O3","-g0","-DNDEBUG","-msimd128","-fno-rtti","-fignore-exceptions","-ffp-contract=off"];
const run=(...args)=>execFileSync(zig,[...flags,...args],{cwd:__dirname,stdio:"inherit"});
try{
  const objects=readdirSync(__dirname).filter(name=>name.endsWith(".cpp")).sort().map(name=>{
    const object=join(work,name.replace(".cpp",".o"));
    console.log(name);run("-c",name,"-o",object);return object;
  });
  const output=join(work,"engine.wasm");
  run(...objects,"-mexec-model=reactor","-Wl,--export=choose","-Wl,--export=buffer","-Wl,--export=reserveWeight",
      "-Wl,-z,stack-size=4194304","-Wl,--max-memory=67108864","-s","-o",output);
  const wasm=readFileSync(output),bundle=join(pack,"guandan.bin.gz"),old=gunzipSync(readFileSync(bundle));
  const size=old.readUInt32LE(0),head=Buffer.alloc(4);head.writeUInt32LE(wasm.length);
  console.log("engine",wasm.length,sha(wasm),wasm.equals(old.subarray(4,4+size))?"same as the package":"changed");
  if(!wasm.equals(old.subarray(4,4+size))){
    const data=Buffer.concat([head,wasm,old.subarray(4+size)]),index=join(pack,"index.cjs");
    writeFileSync(bundle,gzipSync(data,{level:9}));
    writeFileSync(index,readFileSync(index,"utf8").replace(/const digest="[0-9a-f]{64}"/,`const digest="${sha(data)}"`));
  }
}finally{rmSync(work,{recursive:true,force:true});}
