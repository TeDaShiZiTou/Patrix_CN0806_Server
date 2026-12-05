#pragma once
// Included only by the disposable REBORN_GUNPLAY_QA host. These probes observe
// the original AI lookup and NPC constructor; no resource or damage is replaced.
struct GunCoverageNpcIdentity {
    BYTE* pve=nullptr;
    DWORD id=0xffffffffu;
    int ai=-1;
    std::string resource;
};
static std::map<std::pair<BYTE*,int>,std::string> gunCoverageAiResources;
static std::map<BYTE*,GunCoverageNpcIdentity> gunCoverageNpcIdentities;
static std::string gunCoverageTargetResource;
static DWORD gunCoverageAuthorityAt,gunCoverageVisibleAt,gunCoverageFeedbackAt;
static DWORD gunCoverageAuthorityId=0xffffffffu,gunCoverageVisibleId=0xffffffffu;
static unsigned gunCoverageAuthorityDamage,gunCoverageVisibleDamage,gunCoverageFeedbackDamage;
static bool gunCoverageAcceptedHit;
static void gunCoverageTryAccept() {
    if(gunCoverageAcceptedHit || !gunCoverageAuthorityAt || !gunCoverageVisibleAt || !gunCoverageFeedbackAt ||
       gunCoverageAuthorityId!=gunCoverageVisibleId || gunCoverageAuthorityAt!=gunCoverageVisibleAt ||
       gunCoverageAuthorityDamage!=gunCoverageVisibleDamage || gunCoverageAuthorityDamage!=gunCoverageFeedbackDamage ||
       (gunCoverageFeedbackAt>gunCoverageAuthorityAt?gunCoverageFeedbackAt-gunCoverageAuthorityAt:
         gunCoverageAuthorityAt-gunCoverageFeedbackAt)>20)return;
    gunCoverageAcceptedHit=true;
    fprintf(logfile,"GUNCOV acceptedhit ms=%lu target=%lu damage=%u resource=%s nativeCollision=1 authorityHp=1 nativeFeedback=1\n",
        gunCoverageAuthorityAt,gunCoverageAuthorityId,gunCoverageAuthorityDamage,gunCoverageTargetResource.c_str());
    fflush(logfile);
}
static int (__thiscall* gunCoverageOriginalAiLookup)(void*,const char*);
using GunCoverageCreateNpc=BYTE* (__thiscall*)(void*,int,int,int,int,void*,void*,void*);
static GunCoverageCreateNpc gunCoverageOriginalCreateNpc;
static void* gunplayDetour(DWORD offset,void* replacement,const BYTE* expected,int size);
static int __fastcall gunCoverageAiLookup(BYTE* pve,void*,const char* resource) {
    int index=gunCoverageOriginalAiLookup(pve,resource);
    if(index>=0 && resource){
        gunCoverageAiResources[{pve,index}]=resource;
        fprintf(logfile,"GUNCOV ailookup pve=%lu ai=%d resource=%s readOnly=1\n",(DWORD)pve,index,resource);
    }
    return index;
}
static BYTE* __fastcall gunCoverageCreateNpc(BYTE* pve,void*,int ai,int allocateId,int id,int spawn,void* positions,void* rotations,void* states) {
    BYTE* wrapper=gunCoverageOriginalCreateNpc(pve,ai,allocateId,id,spawn,positions,rotations,states);
    if(wrapper){
        GunCoverageNpcIdentity identity;identity.pve=pve;identity.id=*(DWORD*)(wrapper+88);identity.ai=ai;
        auto found=gunCoverageAiResources.find({pve,ai});
        // 37960 compares this exact native AI-table string at a 16-byte stride.
        // Read it independently at construction and require agreement with the
        // observed lookup whenever that lookup was seen for this manager.
        const char* tableResource=nullptr;
        int count=*(int*)(pve+180);BYTE* rows=*(BYTE**)(pve+172);
        if(ai>=0 && ai<count && rows)tableResource=*(const char**)(rows+16*ai);
        bool agrees=tableResource && (found==gunCoverageAiResources.end() || found->second==tableResource);
        if(agrees)identity.resource=tableResource;
        gunCoverageNpcIdentities[wrapper]=identity;
        fprintf(logfile,"GUNCOV npcspawn pve=%lu manager=%lu wrapper=%lu id=%lu ai=%d resource=%s lookupObserved=%d tableAgrees=%d allocateId=%d requestedId=%d spawn=%d readOnly=1\n",
            (DWORD)pve,*(DWORD*)(pve+12),(DWORD)wrapper,identity.id,ai,
            identity.resource.empty()?"UNKNOWN":identity.resource.c_str(),
            found!=gunCoverageAiResources.end(),agrees,allocateId,id,spawn);
        fflush(logfile);
    }
    return wrapper;
}
static const GunCoverageNpcIdentity* gunCoverageIdentity(BYTE* wrapper,BYTE* manager=nullptr) {
    auto found=gunCoverageNpcIdentities.find(wrapper);
    if(found==gunCoverageNpcIdentities.end() || !wrapper ||
       found->second.id!=*(DWORD*)(wrapper+88) || found->second.resource.empty())return nullptr;
    if(manager && found->second.pve!=*(BYTE**)(manager+24))return nullptr;
    return &found->second;
}
static bool gunCoverageInstallIdentity() {
    const BYTE lookupBytes[]={0x53,0x55,0x8b,0x6c,0x24,0x0c};
    BYTE createBytes[]={0x6a,0xff,0x68,0,0,0,0};
    *(DWORD*)(createBytes+3)=(DWORD)(battleCore+0x10599b);
    gunCoverageOriginalAiLookup=(decltype(gunCoverageOriginalAiLookup))gunplayDetour(
        0x37960,(void*)gunCoverageAiLookup,lookupBytes,sizeof(lookupBytes));
    gunCoverageOriginalCreateNpc=(GunCoverageCreateNpc)gunplayDetour(
        0x3c700,(void*)gunCoverageCreateNpc,createBytes,sizeof(createBytes));
    bool ok=gunCoverageOriginalAiLookup && gunCoverageOriginalCreateNpc;
    fprintf(logfile,"GUNCOV identityhooks lookup=%d create=%d beforeGameEnter=1 readOnly=1\n",
        gunCoverageOriginalAiLookup!=nullptr,gunCoverageOriginalCreateNpc!=nullptr);fflush(logfile);
    return ok;
}
