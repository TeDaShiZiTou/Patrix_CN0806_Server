#include "cooperative_pve.h"
#include "cooperative_checkpoint.h"
#include "cooperative_continuation.h"
#include <cstdio>
static unsigned checks=0;
static void check(bool value,const char* label){++checks;if(!value){fprintf(stderr,"FAILED %s\n",label);ExitProcess(1);}}
static void word(BYTE* row,int offset,DWORD value){memcpy(row+offset,&value,4);}
int main(){
    {
        reborn::Profile profile;profile.mode=6;profile.scene=0;profile.pvpSession=L"f-1-72";profile.pvpSeat=1;
        profile.pvpIds[0]=100;profile.pvpIds[1]=101;
        reborn::CooperativeCheckpoint latest,decoded;
        strcpy_s(latest.session,"f-1-72");latest.mask=3;latest.npcCount=1;latest.objectiveCount=1;
        latest.npcs[0]={7,18,{1,2,3},300};latest.objectives[0]={1800,2000};latest.commandClock=63.5f;latest.waveClock=90.5f;
        for(int i=0;i<2;++i){auto& p=latest.players[i];p.id=100+i;p.hp=100;p.armor=50;p.level=3;p.xp=10;}
        check(reborn::readCooperativeCheckpoint(&latest,sizeof(latest),profile,decoded) && decoded.npcs[0].hp==300,"round-matched checkpoint decodes");
        profile.pvpSession=L"f-1-73";
        check(!reborn::readCooperativeCheckpoint(&latest,sizeof(latest),profile,decoded),"following round rejects previous checkpoint");
        profile.pvpSession=L"f-1-72";profile.difficulty=1;
        check(!reborn::readCooperativeCheckpoint(&latest,sizeof(latest),profile,decoded),"checkpoint rejects different difficulty");
        profile.difficulty=0;
        check(!reborn::readCooperativeCheckpoint(&latest,sizeof(latest)-1,profile,decoded),"truncated checkpoint rejected");
        latest.npcCount=2;latest.npcs[1]=latest.npcs[0];
        check(!reborn::readCooperativeCheckpoint(&latest,sizeof(latest),profile,decoded),"duplicate native NPC rejected");
        latest.npcCount=1;latest.npcs[0].position[0]=std::nanf("");
        check(!reborn::readCooperativeCheckpoint(&latest,sizeof(latest),profile,decoded),"nonfinite NPC position rejected");
        latest.npcs[0].position[0]=1;latest.objectives[0].hp=2001;
        check(!reborn::readCooperativeCheckpoint(&latest,sizeof(latest),profile,decoded) && decoded.objectives[0].hp==1800,"invalid objective leaves validated checkpoint intact");
        reborn::CooperativeContinuation continuation;
        continuation.waveCount=4;continuation.spawnDelay=-.05f;continuation.players[1].weaponMask=63;continuation.players[1].slot=5;
        check(reborn::validCooperativeContinuation(continuation,decoded),"remaining wave and six-slot continuation accepts native elapsed timer");
        continuation.waveCount=continuation.maxWaves+1;
        check(!reborn::validCooperativeContinuation(continuation,decoded),"over-capacity wave continuation rejected");continuation.waveCount=4;
        continuation.players[1].ammo[0]=-2;
        check(!reborn::validCooperativeContinuation(continuation,decoded),"invalid restored ammunition rejected");continuation.players[1].ammo[0]=0;
        continuation.players[1].rotation[2]=std::nanf("");
        check(!reborn::validCooperativeContinuation(continuation,decoded),"nonfinite restored camera rejected");
        reborn::CooperativeContinuation::Wave wave;wave.clock=120;wave.amount=20;
        check(reborn::validCooperativeWave(wave),"remaining wave with native timestamp accepted");wave.clock=std::nanf("");
        check(!reborn::validCooperativeWave(wave),"invalid remaining wave timestamp rejected");
    }
    reborn::CooperativeNpcHealth health;health.id=65535;health.health=450;health.sequence=7;
    reborn::CooperativeNpcHealth decoded;
    check(reborn::readCooperativeNpcHealth(&health,sizeof(health),6,1,6,decoded) && decoded.id==65535 && decoded.health==450,"guest reads authoritative NPC HP");
    for(int seat:{0,-1,4})check(!reborn::readCooperativeNpcHealth(&health,sizeof(health),6,seat,6,decoded),"host or invalid seat rejects NPC state input");
    for(int mode:{0,5})check(!reborn::readCooperativeNpcHealth(&health,sizeof(health),mode,1,6,decoded),"PVP rejects cooperative HP state");
    check(!reborn::readCooperativeNpcHealth(&health,sizeof(health)-1,6,1,6,decoded),"truncated NPC state rejected");
    check(!reborn::readCooperativeNpcHealth(&health,sizeof(health)+1,6,1,6,decoded),"overlong NPC state rejected");
    check(!reborn::readCooperativeNpcHealth(&health,sizeof(health),6,1,7,decoded),"duplicate NPC state rejected");
    check(!reborn::readCooperativeNpcHealth(&health,sizeof(health),6,1,8,decoded),"old NPC state rejected");
    health.health=0;check(reborn::readCooperativeNpcHealth(&health,sizeof(health),6,3,6,decoded),"dead NPC zero HP accepted");
    health.health=-1;check(!reborn::readCooperativeNpcHealth(&health,sizeof(health),6,1,6,decoded),"negative NPC HP rejected");
    health.health=10000001;check(!reborn::readCooperativeNpcHealth(&health,sizeof(health),6,1,6,decoded),"excessive NPC HP rejected");
    health.health=450;health.id=65536;check(!reborn::readCooperativeNpcHealth(&health,sizeof(health),6,1,6,decoded),"invalid NPC ID rejected");
    health.id=0;health.version=2;check(!reborn::readCooperativeNpcHealth(&health,sizeof(health),6,1,6,decoded),"unknown NPC state version rejected");
    health.version=1;health.magic=0;check(!reborn::readCooperativeNpcHealth(&health,sizeof(health),6,1,6,decoded),"native command cannot masquerade as NPC state");
    reborn::Profile profile;profile.mode=6;profile.pvpSession=L"room-generation-7";
    for(int i=0;i<4;++i)profile.pvpIds[i]=100+i;
    profile.pvpMask=15;profile.pvpSeat=1;
    reborn::CooperativePveStatistics statistics,parsed;statistics.mask=15;
    for(int i=0;i<4;++i){statistics.players[i].id=100+i;statistics.players[i].counters[0]=i*100;statistics.players[i].counters[1]=i*100+1;statistics.players[i].counters[2]=i+1;statistics.players[i].damage=i*100.25;}
    check(reborn::readCooperativePveStatistics(&statistics,sizeof(statistics),profile,parsed) && !memcmp(&statistics,&parsed,sizeof(parsed)),"complete authoritative result counters match all four IDs");
    check(!reborn::readCooperativePveStatistics(nullptr,sizeof(statistics),profile,parsed),"null statistics batch rejected");
    for(size_t length:{size_t(0),sizeof(statistics)-1,sizeof(statistics)+1})check(!reborn::readCooperativePveStatistics(&statistics,length,profile,parsed),"incomplete or overlong statistics batch rejected");
    for(int seat:{-1,0,4}){profile.pvpSeat=seat;check(!reborn::readCooperativePveStatistics(&statistics,sizeof(statistics),profile,parsed),"host or invalid statistics destination rejected");}
    profile.pvpSeat=1;
    for(int seat=0;seat<4;++seat){
        statistics.players[seat].id=999;check(!reborn::readCooperativePveStatistics(&statistics,sizeof(statistics),profile,parsed),"foreign statistics cannot replace a roster member");statistics.players[seat].id=100+seat;
        for(int field=0;field<3;++field){LONG previous=statistics.players[seat].counters[field];statistics.players[seat].counters[field]=-1;check(!reborn::readCooperativePveStatistics(&statistics,sizeof(statistics),profile,parsed),"negative native counter rejected atomically");statistics.players[seat].counters[field]=previous;}
    }
    check(!memcmp(&statistics,&parsed,sizeof(parsed)),"rejected statistics preserve the complete prior output");
    for(double damage:{-1.0,std::nan(""),HUGE_VAL,2147483648.0}){statistics.players[0].damage=damage;check(!reborn::readCooperativePveStatistics(&statistics,sizeof(statistics),profile,parsed),"invalid or unrenderable damage rejected");}statistics.players[0].damage=0;
    LONG totals[3];check(reborn::cooperativePveTotals(statistics,totals) && totals[0]==600 && totals[1]==10 && totals[2]==600,"native totals truncate each player's encoded double before summing");
    statistics.players[0].counters[2]=15;check(!reborn::readCooperativePveStatistics(&statistics,sizeof(statistics),profile,parsed),"invalid final defense level rejected");statistics.players[0].counters[2]=1;
    statistics.reserved=1;check(!reborn::readCooperativePveStatistics(&statistics,sizeof(statistics),profile,parsed),"reserved statistics header rejected");statistics.reserved=0;
    statistics.version=3;check(!reborn::readCooperativePveStatistics(&statistics,sizeof(statistics),profile,parsed),"unknown statistics version rejected");statistics.version=2;
    statistics.magic=0;check(!reborn::readCooperativePveStatistics(&statistics,sizeof(statistics),profile,parsed),"native command cannot masquerade as statistics");statistics.magic=0x53505650;
    statistics.mask=7;check(!reborn::readCooperativePveStatistics(&statistics,sizeof(statistics),profile,parsed),"partial statistics roster rejected");
    profile.pvpMask=statistics.mask=3;statistics.players[2]={};statistics.players[3]={};
    check(reborn::readCooperativePveStatistics(&statistics,sizeof(statistics),profile,parsed),"two-player result counters accepted");
    statistics.players[3].counters[0]=1;check(!reborn::readCooperativePveStatistics(&statistics,sizeof(statistics),profile,parsed),"unused statistics seat must be empty");statistics.players[3]={};
    profile.mode=5;check(!reborn::readCooperativePveStatistics(&statistics,sizeof(statistics),profile,parsed),"PVP rejects PVE result counters");profile.mode=6;
    profile.pvpIds[1]=profile.pvpIds[0];statistics.players[1].id=statistics.players[0].id;check(!reborn::readCooperativePveStatistics(&statistics,sizeof(statistics),profile,parsed),"duplicate participant identity rejected");profile.pvpIds[1]=101;
    BYTE records[4*116]={};reborn::pvp::Result results[4]={},previous[4]={};
    for(DWORD mask:{3u,5u,7u,9u,11u,13u,15u})for(DWORD outcome:{0u,1u}){
        profile.pvpMask=mask;int count=0;
        for(int i=3;i>=0;--i)if(mask&(1u<<i)){BYTE* row=records+116*count++;memset(row,0,116);word(row,4,100+i);word(row,8,2100+i*37);word(row,28,1800+i*43);word(row,64,301);word(row,72,6);word(row,80,outcome==0);word(row,84,1);}
        check(reborn::cooperativePveResults(profile,records,count*116,outcome,results),"sparse roster and reversed native order settle");
        memcpy(previous,results,sizeof(results));
        for(int i=0;i<4;++i)check((mask&(1u<<i))?(results[i].id==100u+i && results[i].complete && results[i].won==(outcome==0) && results[i].stats.mode==6):(results[i].complete==0),"reward identity and cooperative outcome belong to each seat");
        check(reborn::cooperativePveResults(profile,records,count*116,outcome,results) && !memcmp(previous,results,sizeof(results)),"replayed native result gives identical per-account reward");
        check(!reborn::cooperativePveResults(profile,records,(count-1)*116,outcome,results),"partial batch cannot publish rewards");
        word(records,4,999);check(!reborn::cooperativePveResults(profile,records,count*116,outcome,results),"unknown result ID rejected");
        word(records,4,reborn::statWord(records+116,4));check(!reborn::cooperativePveResults(profile,records,count*116,outcome,results),"duplicate result cannot replace another player");
        check(!memcmp(previous,results,sizeof(results)),"rejected batch leaves output intact");
    }
    profile.pvpMask=3;memset(records,0,sizeof(records));for(int i=0;i<2;++i){word(records+i*116,4,100+i);word(records+i*116,72,6);word(records+i*116,8,10000001);}
    check(!reborn::cooperativePveResults(profile,records,232,0,results),"out-of-range native rewards rejected");
    word(records,8,1);word(records+116,8,1);word(records,72,5);
    check(!reborn::cooperativePveResults(profile,records,232,0,results),"PVP statistics cannot masquerade as a PVE batch");
    word(records,72,6);check(!reborn::cooperativePveResults(profile,records,232,2,results),"unknown cooperative outcome rejected");
    check(!reborn::cooperativePveResults(profile,records,233,0,results),"partial native record rejected");
    for(DWORD humanMask:{1u,3u,5u,15u})for(int target:{2,4,16}){
        reborn::Profile p;p.mode=6;p.scene=0;p.botTargetPlayers=target;p.settlementOwner=100;p.session=L"solo-ai-test";
        if(humanMask!=1){p.pvpMask=humanMask;p.pvpSeat=humanMask==5?2:1;p.pvpSession=L"f-1-80";}
        for(int seat=0;seat<4;++seat)p.pvpIds[seat]=100+seat;
        auto roster=reborn::pveMatchRoster(p);
        BYTE rows[16*116]={};int count=0;
        for(int seat=15;seat>=0;--seat)if(roster.fullMask&(1u<<seat)){
            BYTE* r=rows+116*count++;word(r,4,reborn::pveRosterRoleId(p,roster,seat));
            word(r,8,200);word(r,28,180);word(r,64,50);word(r,72,6);word(r,84,1);
        }
        reborn::pvp::Result batch[4]={},saved[4]={};
        check(reborn::pveRosterResults(p,rows,count*116,0,batch),"AI PvE result validates complete native roster up to sixteen");
        for(int seat=0;seat<4;++seat)check((humanMask&(1u<<seat))?(batch[seat].complete && batch[seat].id==100u+seat && batch[seat].won):!batch[seat].complete,"only real accounts receive PvE rewards");
        memcpy(saved,batch,sizeof(batch));
        check(reborn::pveRosterResults(p,rows,count*116,0,batch) && !memcmp(saved,batch,sizeof(batch)),"AI roster reward replay is deterministic");
        check(!reborn::pveRosterResults(p,rows,(count-1)*116,0,batch),"missing human or AI result rejects partial settlement");
        DWORD id=reborn::statWord(rows,4);word(rows,4,0x70000180);
        check(!reborn::pveRosterResults(p,rows,count*116,0,batch) && !memcmp(saved,batch,sizeof(batch)),"foreign AI identity cannot publish any rewards");word(rows,4,id);
        if(humanMask==1)continue;
        reborn::CooperativeCheckpoint state,readback;strcpy_s(state.session,"f-1-80");state.mask=humanMask;state.botMask=roster.botMask;
        reborn::CooperativePveStatistics stats,parsed;stats.mask=roster.fullMask;
        for(int seat=0;seat<16;++seat)if(roster.fullMask&(1u<<seat)){
            auto& r=state.players[seat];r.id=reborn::pveRosterRoleId(p,roster,seat);r.hp=100;r.level=1;r.position[0]=(float)seat;
            stats.players[seat].id=r.id;stats.players[seat].counters[0]=seat;stats.players[seat].counters[2]=1;
        }
        check(reborn::readCooperativeCheckpoint(&state,sizeof(state),p,readback),"AI health, progression and position survive checkpoint serialization");
        check(reborn::readCooperativePveStatistics(&stats,sizeof(stats),p,parsed),"AI statistics batch includes every friendly actor");
        if(roster.botMask){
            int bot=0;while(!(roster.botMask&(1u<<bot)))++bot;
            state.players[bot].id=999;
            check(!reborn::readCooperativeCheckpoint(&state,sizeof(state),p,readback),"checkpoint rejects wrong AI identity");state=readback;
            stats.players[bot].id=999;
            check(!reborn::readCooperativePveStatistics(&stats,sizeof(stats),p,parsed),"AI counter batch rejects unknown identity");
            reborn::CooperativeContinuation extra;extra.players[bot].slot=1;extra.players[bot].weaponMask=3;extra.players[bot].ammo[1]=8;
            check(reborn::validCooperativeContinuation(extra,state),"AI active weapon and ammo are retained for host migration");
            extra.players[bot].ammo[1]=-2;check(!reborn::validCooperativeContinuation(extra,state),"AI continuation rejects invalid ammo");
        }
    }
    printf("Cooperative PVE checks passed=%u\n",checks);return 0;
}
