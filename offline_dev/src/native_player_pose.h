#pragma once

// ell_md.dll's cached IAnimatedMeshX keeps mutable joint matrices. Sparse
// animation tracks leave untouched joints at the preceding actor's pose.
// Start each player's evaluation from the resource's native RestTransform;
// the original evaluator still applies all tracks, blends and skinning.
using NativeMeshAnimate=int (__thiscall*)(void*,int,int,int,int,int,int,int,int,int,int,int);
static NativeMeshAnimate originalPlayerMeshAnimate;
static BYTE* playerPoseVtable;
static std::vector<BYTE*> playerPoseResources;
static unsigned long playerPoseEvaluations;
static int __fastcall animatePlayerMesh(BYTE* resource,void*,int output,int frames,int frameCount,int blendFrames,int blendCount,int blends,int detail,int first,int last,int extras,int extraData) {
    if(resource && ((playerPoseVtable && *(BYTE**)resource==playerPoseVtable) ||
       std::find(playerPoseResources.begin(),playerPoseResources.end(),resource)!=playerPoseResources.end())){
        BYTE** joints=*(BYTE***)(resource+72);DWORD count=*(DWORD*)(resource+80);
        if(joints && count<=4096){
            for(DWORD index=0;index<count;++index)if(BYTE* joint=joints[index])memcpy(joint+144,joint+16,64);
            ++playerPoseEvaluations;
        }
    }
    return originalPlayerMeshAnimate(resource,output,frames,frameCount,blendFrames,blendCount,blends,detail,first,last,extras,extraData);
}
static bool installPlayerPoseRepair(BYTE* gm,BYTE* authority,int seatLimit=16) {
#ifdef REBORN_LOCAL_PVP_QA
    char legacy[8]={};if(GetEnvironmentVariableA("REBORN_QA_LEGACY_SKIN",legacy,sizeof(legacy))){fprintf(logfile,"Player pose repair disabled for negative control\n");return true;}
#endif
    if(originalPlayerMeshAnimate)return true;
    BYTE* engine=(BYTE*)GetModuleHandleW(L"ell_md.dll");
    const BYTE expected[]={0x83,0xec,0x28,0x53,0x55,0x56,0x8b,0xf1};
    if(!engine || !verifyModule(L"ell_md.dll","a239f8dd7d6669d7639a38e99485809c154b0d88ebe33de67c5494b865808591") || memcmp(engine+0xce9d0,expected,sizeof(expected)))return false;
    playerPoseVtable=engine+0x21406c;
    if(seatLimit<1)seatLimit=1;
    if(seatLimit>16)seatLimit=16;
    for(BYTE* manager:{gm,authority})if(manager)for(int seat=0;seat<seatLimit;++seat){
        BYTE* player=*(BYTE**)(manager+28+seat*4);BYTE* body=player?*(BYTE**)(player+172):nullptr;BYTE* node=body?*(BYTE**)(body+4):nullptr;
        if(!node || *(BYTE**)node!=battleCore+0x14304c)continue;
        for(int offset:{228,248})if(BYTE* animation=*(BYTE**)(node+offset)){
            if((*(BYTE***)animation)[236/4]!=engine+0x95380)continue;
            BYTE* resource=*(BYTE**)(animation+224);
            if(resource && *(BYTE**)resource==playerPoseVtable && std::find(playerPoseResources.begin(),playerPoseResources.end(),resource)==playerPoseResources.end())playerPoseResources.push_back(resource);
        }
    }
    // The first five bytes are complete instructions: sub esp,28h; push ebx;
    // push ebp. They have no relative operands and are safe to trampoline.
    BYTE* target=engine+0xce9d0;BYTE* stub=(BYTE*)VirtualAlloc(nullptr,10,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE);
    if(!stub)return false;
    memcpy(stub,target,5);stub[5]=0xe9;*(DWORD*)(stub+6)=(DWORD)((target+5)-(stub+10));
    FlushInstructionCache(GetCurrentProcess(),stub,10);
    originalPlayerMeshAnimate=(NativeMeshAnimate)stub;
    redirectBattleCall(target,(void*)animatePlayerMesh);
    fprintf(logfile,"Player pose repair installed resources=%zu vtable=%p nativeRestTransform=1\n",playerPoseResources.size(),playerPoseVtable);fflush(logfile);
    return true;
}
