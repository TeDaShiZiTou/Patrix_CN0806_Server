#include "native_mode5_elapsed.h"
#define REBORN_LOCAL_PVP_QA
#include "native_mode5_elapsed_probe.h"
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <vector>

static unsigned checks=0;
static void check(bool passed,const char* label){++checks;if(!passed){std::fprintf(stderr,"FAIL %s\n",label);std::exit(1);}}
int main(){
    using reborn::nativeMode5SecondsDecision;
    for(DWORD mode=0;mode<9;++mode)if(mode!=5){auto d=nativeMode5SecondsDecision(mode,0,true,600.75f);check(d.seconds==0 && !d.usedElapsed,"other modes retain native record");}
    for(DWORD raw:{1u,600u,86400u,0xffffffffu}){auto d=nativeMode5SecondsDecision(5,raw,true,602.75f);check(d.seconds==raw && !d.usedElapsed,"nonzero native record is authoritative");}
    auto missing=nativeMode5SecondsDecision(5,0,false,600.0f);check(!missing.usedElapsed && missing.seconds==0,"missing native elapsed source keeps zero");
    for(float bad:{-1.0f,-0.01f,86400.01f,1.0e20f,std::numeric_limits<float>::infinity(),-std::numeric_limits<float>::infinity(),std::numeric_limits<float>::quiet_NaN()}){auto d=nativeMode5SecondsDecision(5,0,true,bad);check(!d.usedElapsed && d.seconds==0,"invalid native elapsed source keeps zero");}
    for(float source:{0.0f,-0.0f,0.999f,1.0f,1.999f,599.999f,600.0f,600.75f,86399.99f,86400.0f}){auto d=nativeMode5SecondsDecision(5,0,true,source);check(d.usedElapsed && d.seconds==static_cast<DWORD>(source),"bounded native elapsed truncates toward zero");}
    auto empty=reborn::nativeMode5ElapsedProbe(nullptr,nullptr);check(!empty.getterVerified && !empty.timerPresent && !std::isfinite(empty.getter),"absent runtime cannot become an elapsed source");
    // No game module or game object is used in this console test.
    std::vector<BYTE> core(0xc0cc0+32),system(0xe90+sizeof(void*));
    auto mismatch=reborn::nativeMode5ElapsedProbe(core.data(),system.data());
    check(!mismatch.getterVerified && !mismatch.timerPresent && !std::isfinite(mismatch.getter),"unsupported bytes fail closed without a native call");
    for(float source:{0.0f,-0.0f,0.999f,1.0f,1.999f,599.999f,600.0f,600.75f,86399.99f,86400.0f}){auto s=reborn::nativeMode5ElapsedSnapshotValues(source,source);check(s.available && s.seconds==source,"matching finite getter and field form a snapshot");}
    for(float bad:{-1.0f,-0.01f,86400.01f,1.0e20f,std::numeric_limits<float>::infinity(),-std::numeric_limits<float>::infinity(),std::numeric_limits<float>::quiet_NaN()}){
        check(!reborn::nativeMode5ElapsedSnapshotValues(bad,600.0f).available,"invalid getter rejects snapshot");
        check(!reborn::nativeMode5ElapsedSnapshotValues(600.0f,bad).available,"invalid field rejects snapshot");
    }
    check(!reborn::nativeMode5ElapsedSnapshotValues(600.0f,600.25f).available,"getter field disagreement rejects snapshot");
    check(!reborn::nativeMode5ElapsedSnapshot(nullptr,nullptr).available,"null core and system retain unavailable");
    check(!reborn::nativeMode5ElapsedSnapshot(nullptr,system.data()).available,"null core retains unavailable");
    check(!reborn::nativeMode5ElapsedSnapshot(core.data(),nullptr).available,"null system retains unavailable");
    const BYTE* invalid=reinterpret_cast<const BYTE*>(static_cast<ULONG_PTR>(1));
    check(!reborn::nativeMode5ElapsedSnapshot(invalid,system.data()).available,"inaccessible code is contained by read boundary");
    static const BYTE getter[]={0x8b,0x49,0x34,0x85,0xc9,0x74,0x05,0xe9,0x74,0x9e,0xf9,0xff,0xd9,0xee,0xc3};
    static const BYTE leaf[]={0xd9,0x81,0xd0,0,0,0,0xc3};
    std::memcpy(core.data()+0xc0cc0,getter,sizeof(getter));std::memcpy(core.data()+0x5ab40,leaf,sizeof(leaf));
    check(!reborn::nativeMode5ElapsedSnapshot(core.data(),invalid).available,"inaccessible system is contained by read boundary");
    check(!reborn::nativeMode5ElapsedSnapshot(core.data(),system.data()).available,"null UI retains unavailable");
    std::vector<BYTE> ui(0x34+sizeof(void*)),timer(0xd0+sizeof(float));
    const BYTE* uiPointer=ui.data();std::memcpy(system.data()+0xe90,&uiPointer,sizeof(uiPointer));
    check(!reborn::nativeMode5ElapsedSnapshot(core.data(),system.data()).available,"null timer retains unavailable");
    const BYTE* timerPointer=timer.data();std::memcpy(ui.data()+0x34,&timerPointer,sizeof(timerPointer));
    auto setElapsed=[&](float source){std::memcpy(timer.data()+0xd0,&source,sizeof(source));};
    setElapsed(600.75f);core[0x5ab40]^=1;
    check(!reborn::nativeMode5ElapsedSnapshot(core.data(),system.data()).available,"one wrong leaf byte rejects native call");
    core[0x5ab40]^=1;core[0xc0cc0]^=1;
    check(!reborn::nativeMode5ElapsedSnapshot(core.data(),system.data()).available,"one wrong getter byte rejects native call");
    core[0xc0cc0]^=1;std::memcpy(system.data()+0xe90,&invalid,sizeof(invalid));
    check(!reborn::nativeMode5ElapsedSnapshot(core.data(),system.data()).available,"inaccessible UI is contained by read boundary");
    std::memcpy(system.data()+0xe90,&uiPointer,sizeof(uiPointer));std::memcpy(ui.data()+0x34,&invalid,sizeof(invalid));
    check(!reborn::nativeMode5ElapsedSnapshot(core.data(),system.data()).available,"inaccessible timer is contained by read boundary");
    std::memcpy(ui.data()+0x34,&timerPointer,sizeof(timerPointer));
    for(float bad:{-1.0f,-0.01f,86400.01f,1.0e20f,std::numeric_limits<float>::infinity(),-std::numeric_limits<float>::infinity(),std::numeric_limits<float>::quiet_NaN()}){setElapsed(bad);check(!reborn::nativeMode5ElapsedSnapshot(core.data(),system.data()).available,"invalid field rejects before nonexecutable synthetic code");}
    setElapsed(600.75f);auto denied=reborn::nativeMode5ElapsedSnapshot(core.data(),system.data());
    check(!denied.available,"nonexecutable synthetic getter call is contained by read boundary");
    auto retained=nativeMode5SecondsDecision(5,0,denied.available,denied.seconds);
    check(!retained.usedElapsed && retained.seconds==0,"getter execution failure preserves raw zero");
    // Execute only the exact, two pure getter instruction sequences in an
    // isolated synthetic allocation. This is not a live retail runtime.
    BYTE* executable=static_cast<BYTE*>(VirtualAlloc(nullptr,core.size(),MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE));
    check(executable!=nullptr,"synthetic getter allocation succeeds");
    std::memcpy(executable,core.data(),core.size());DWORD protection=0;
    check(VirtualProtect(executable,core.size(),PAGE_EXECUTE_READ,&protection)!=0,"synthetic getter becomes execute read");
    check(FlushInstructionCache(GetCurrentProcess(),executable,core.size())!=0,"synthetic getter instruction cache is synchronized");
    setElapsed(600.75f);auto snapshot=reborn::nativeMode5ElapsedSnapshot(executable,system.data());
    check(snapshot.available && snapshot.seconds==600.75f,"verified synthetic getter reads the same elapsed field");
    auto applied=nativeMode5SecondsDecision(5,0,snapshot.available,snapshot.seconds);
    check(applied.usedElapsed && applied.seconds==600,"snapshot feeds only candidate offline seconds");
    setElapsed(0.0f);snapshot=reborn::nativeMode5ElapsedSnapshot(executable,system.data());
    check(snapshot.available && snapshot.seconds==0.0f,"zero elapsed remains a valid zero snapshot");
    applied=nativeMode5SecondsDecision(5,123,snapshot.available,snapshot.seconds);
    check(!applied.usedElapsed && applied.seconds==123,"snapshot never replaces nonzero raw seconds");
    for(float bad:{-1.0f,-0.01f,86400.01f,1.0e20f,std::numeric_limits<float>::infinity(),-std::numeric_limits<float>::infinity(),std::numeric_limits<float>::quiet_NaN()}){
        setElapsed(bad);snapshot=reborn::nativeMode5ElapsedSnapshot(executable,system.data());
        check(!snapshot.available,"invalid synthetic runtime field retains unavailable");
        applied=nativeMode5SecondsDecision(5,0,snapshot.available,snapshot.seconds);
        check(!applied.usedElapsed && applied.seconds==0,"unavailable runtime snapshot preserves raw zero");
    }
    check(VirtualFree(executable,0,MEM_RELEASE)!=0,"synthetic getter allocation is released");
    std::printf("%u native mode5 elapsed policy/probe checks passed\n",checks);
}
