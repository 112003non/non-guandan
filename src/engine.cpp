// WebAssembly entry points. JavaScript writes a request into buffer(), supplies parameters
// through reserveWeight(), and reads the chosen move from choose(). There is no file system.
#include "weights.hpp"
#include "request.hpp"
#include <map>
#include <cstring>

extern "C" __attribute__((import_module("engine"),import_name("weight"))) void weightUsed(const char*);
static std::map<std::string,std::string> files;
static char input[65536], reply[131072];
std::string weightBytes(const std::string& name){
    weightUsed(name.c_str());
    auto it=files.find(name);
    if(it==files.end()) __builtin_trap();
    std::string result=std::move(it->second);
    files.erase(it);
    return result;
}

extern "C" void* __cxa_allocate_exception(size_t){__builtin_trap();}
extern "C" void __cxa_throw(void*,void*,void*){__builtin_trap();}
extern "C" char* buffer(){return input;}
extern "C" char* reserveWeight(int n){
    if(n<=0||n>4000000||files.size()>50)__builtin_trap();
    auto& dest=files[input];dest.resize(n);
    return dest.data();
}
extern "C" const char* choose(){
    std::istringstream in(input);
    std::ostringstream out;
    auto* before=std::cin.rdbuf(in.rdbuf());
    auto* prev=std::cout.rdbuf(out.rdbuf());
    std::cin.clear();std::cout.clear();
    if(runRequest())__builtin_trap();
    std::cin.rdbuf(before);std::cout.rdbuf(prev);
    auto s=out.str();
    if(s.size()>=sizeof reply)__builtin_trap();
    std::memcpy(reply,s.c_str(),s.size()+1);
    return reply;
}

extern "C" int __cxa_thread_atexit(void(*)(void*),void*,void*){return 0;}
