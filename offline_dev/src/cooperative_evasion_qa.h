#pragma once
// Both probe modes share every observer and movement sample. Only the native
// DirectInput E sample differs; no observer writes gameplay state.
enum class CooperativeQaEvasionMode { Off, Probe, ProbeOff, Auto, AutoOff };
static CooperativeQaEvasionMode cooperativeQaEvasionMode=CooperativeQaEvasionMode::Off;
static bool cooperativeQaEvasionKeyDown=false;
static DWORD cooperativeQaEvasionInputEvent=0,cooperativeQaEvasionLastSample=0;
static DWORD cooperativeQaEvasionLastQuery=0,cooperativeQaSpecialQueryEvent=0;
static int cooperativeQaEvasionLastQueryValue=-1;
enum class CooperativeQaEvasionStage { Idle, Prepare, Enter, EnterRelease, Move, MoveRelease, Exit, ExitRelease, Rest, Done, RecoverRelease, RecoverExit };
static CooperativeQaEvasionStage cooperativeQaEvasionStage=CooperativeQaEvasionStage::Idle;
static unsigned cooperativeQaEvasionCycle=0,cooperativeQaEvasionStageSamples=0,cooperativeQaEvasionRecoveryAttempts=0;
static float cooperativeQaEvasionStageClock=-1,cooperativeQaEvasionDoneClock=-1;
static bool cooperativeQaEvasionFailed=false,cooperativeQaEvasionSupported=false;
static reborn::cooperativeqa::Input cooperativeQaEvasionAutoMovement{},cooperativeQaEvasionAutoContext{};
static unsigned cooperativeQaEvasionAutoSequence=0,cooperativeQaEvasionAutoFaults=0;
static float cooperativeQaEvasionAutoLastClock=-1,cooperativeQaEvasionAutoRejectedClock=-1;
static float cooperativeQaEvasionAutoTriggerUntilClock=-1;
static bool cooperativeQaEvasionAutoCommitted=false,cooperativeQaEvasionPreparePositionValid=false;
static unsigned cooperativeQaEvasionSettledSamples=0;
static reborn::cooperativeqa::Point cooperativeQaEvasionPreparePosition{};
static reborn::cooperativeqa::EvasionCorridor cooperativeQaEvasionCorridor{};
static bool cooperativeQaEvasionAutomatic() {
    return cooperativeQaEvasionMode==CooperativeQaEvasionMode::Auto||cooperativeQaEvasionMode==CooperativeQaEvasionMode::AutoOff;
}
static const char* cooperativeQaEvasionStageName(CooperativeQaEvasionStage stage) {
    switch(stage){
    case CooperativeQaEvasionStage::Idle:return "idle";case CooperativeQaEvasionStage::Prepare:return "prepare";
    case CooperativeQaEvasionStage::Enter:return "enter";
    case CooperativeQaEvasionStage::EnterRelease:return "enter-release";case CooperativeQaEvasionStage::Move:return "move";
    case CooperativeQaEvasionStage::MoveRelease:return "move-release";case CooperativeQaEvasionStage::Exit:return "exit";
    case CooperativeQaEvasionStage::ExitRelease:return "exit-release";case CooperativeQaEvasionStage::Rest:return "rest";
    case CooperativeQaEvasionStage::Done:return "done";case CooperativeQaEvasionStage::RecoverRelease:return "recover-release";
    case CooperativeQaEvasionStage::RecoverExit:return "recover-exit";
    }return "unknown";
}
using CooperativeQaNativeInputQuery=unsigned char (__thiscall*)(void*,unsigned);
using CooperativeQaNativeSpecialDispatch=DWORD (__thiscall*)(void*);
using CooperativeQaNativeSpecialAction=DWORD (__thiscall*)(void*,void*,int,int);
using CooperativeQaNativeSpecialState=DWORD (__thiscall*)(void*,float);
static CooperativeQaNativeInputQuery cooperativeQaOriginalInputQuery=nullptr;
static CooperativeQaNativeSpecialDispatch cooperativeQaOriginalSpecialDispatch=nullptr;
static CooperativeQaNativeSpecialAction cooperativeQaOriginalSpecialAuthority=nullptr,cooperativeQaOriginalSpecialVisible=nullptr;
static CooperativeQaNativeSpecialState cooperativeQaOriginalSpecialState=nullptr;
struct CooperativeQaSpecialScope { DWORD dispatchEvent,actionEvent;int actor; };
__declspec(thread) static CooperativeQaSpecialScope cooperativeQaSpecialScope={0,0,-1};
using CooperativeQaNativeGroundQuery=unsigned char (__thiscall*)(void*);
static bool cooperativeQaReadGroundBytes(const void* address,void* bytes,SIZE_T size) {
    SIZE_T copied=0;
    return address&&ReadProcessMemory(GetCurrentProcess(),address,bytes,size,&copied)&&copied==size;
}
static bool cooperativeQaGroundSignature(const BYTE* address,const BYTE* expected,SIZE_T size) {
    BYTE bytes[32]={};
    return size<=sizeof(bytes)&&cooperativeQaReadGroundBytes(address,bytes,size)&&memcmp(bytes,expected,size)==0;
}
static reborn::cooperativeqa::NativeGroundQuery cooperativeQaReadNativeGround(BYTE* unit) {
    using reborn::cooperativeqa::NativeGroundQuery;
    NativeGroundQuery sample{};
    BYTE* module=(BYTE*)GetModuleHandleW(L"ell_md.dll");
    if(!unit||!module||!battleCore)return sample;
    // Four-seat readback of the original ell_md.dll, SHA-256 A239F8DD...808591.
    // Validate both forwarding thunks and the entire inner true/false branch.
    // In particular, 154620 defines AL only; a DWORD return would read stale EAX.
    static BYTE* checkedModule=nullptr;static bool signatures=false;
    if(module!=checkedModule){
        checkedModule=module;
        const BYTE outer1C[]={0x8b,0x49,0x38,0x8b,0x01,0x8b,0x50,0x28,0xff,0xe2};
        const BYTE outer44[]={0x8b,0x49,0x38,0x8b,0x01,0x8b,0x50,0x2c,0xff,0xe2};
        const BYTE inner28[]={0x8a,0x41,0x48,0xc3};
        const BYTE inner2C[]={0x80,0x79,0x49,0x00,0x74,0x0c,0x80,0x79,0x4a,0x00,0x75,0x06,
                              0xb8,0x01,0x00,0x00,0x00,0xc3,0x33,0xc0,0xc3};
        const BYTE branch1C[]={0x84,0xc0,0x0f,0x84,0x3e,0x01,0x00,0x00};
        const BYTE branch44[]={0x84,0xc0,0x0f,0x85,0x26,0x01,0x00,0x00};
        const BYTE state4[]={0xc7,0x86,0xdc,0x00,0x00,0x00,0x04,0x00,0x00,0x00};
        signatures=cooperativeQaGroundSignature(module+0x8cff0,outer1C,sizeof(outer1C))&&
            cooperativeQaGroundSignature(module+0x8d170,outer44,sizeof(outer44))&&
            cooperativeQaGroundSignature(module+0x154620,inner28,sizeof(inner28))&&
            cooperativeQaGroundSignature(module+0xaf3e0,inner2C,sizeof(inner2C))&&
            cooperativeQaGroundSignature((BYTE*)battleCore+0x24201,branch1C,sizeof(branch1C))&&
            cooperativeQaGroundSignature((BYTE*)battleCore+0x24219,branch44,sizeof(branch44))&&
            cooperativeQaGroundSignature((BYTE*)battleCore+0x2432c,state4,sizeof(state4));
        fprintf(logfile,"COOPQA ground-query-signatures verified=%d module=ell_md.dll outer1C=8CFF0 outer44=8D170 inner28=154620 inner2C=AF3E0 returnBits=8 readOnly=1 branch1C=24203 nonzeroBranchState=4\n",signatures);fflush(logfile);
    }
    if(!signatures)return sample;
    BYTE *body=nullptr,*bodyTable=nullptr,*implementation=nullptr,*innerTable=nullptr;
    void *outer1C=nullptr,*outer44=nullptr,*inner28=nullptr,*inner2C=nullptr;
    BYTE flags[3]={};
    if(!cooperativeQaReadGroundBytes(unit+8,&body,sizeof(body))||!body||
       !cooperativeQaReadGroundBytes(body,&bodyTable,sizeof(bodyTable))||!bodyTable||
       !cooperativeQaReadGroundBytes(body+0x38,&implementation,sizeof(implementation))||!implementation||
       !cooperativeQaReadGroundBytes(implementation,&innerTable,sizeof(innerTable))||!innerTable||
       !cooperativeQaReadGroundBytes(bodyTable+0x1c,&outer1C,sizeof(outer1C))||
       !cooperativeQaReadGroundBytes(bodyTable+0x44,&outer44,sizeof(outer44))||
       !cooperativeQaReadGroundBytes(innerTable+0x28,&inner28,sizeof(inner28))||
       !cooperativeQaReadGroundBytes(innerTable+0x2c,&inner2C,sizeof(inner2C))||
       outer1C!=module+0x8cff0||outer44!=module+0x8d170||inner28!=module+0x154620||inner2C!=module+0xaf3e0||
       !cooperativeQaReadGroundBytes(implementation+0x48,flags,sizeof(flags)))return sample;
    sample.query1C=((CooperativeQaNativeGroundQuery)outer1C)(body);
    sample.query44=((CooperativeQaNativeGroundQuery)outer44)(body);
    // A changed lifetime or inconsistent read is unknown and cannot authorize E.
    sample.known=sample.query1C==flags[0]&&sample.query44==(flags[1]!=0&&flags[2]==0?1:0);
    return sample;
}
struct CooperativeQaSpecialSnapshot {
    bool valid=false;int seat=-1,side=-1,health=-1,state220=-1,action292=-1,mode128=-1;
    float gate436=0,gate444=0,gate460=0;
    unsigned flag364=0,flag328=0;float timer224=0,timer308=0,timer324=0,movementX=0,movementZ=0;
    reborn::cooperativeqa::Point position{};
    reborn::cooperativeqa::NativeGroundQuery ground{};
};
static CooperativeQaSpecialSnapshot cooperativeQaReadSpecial(BYTE* player) {
    CooperativeQaSpecialSnapshot sample{};
    BYTE* unit=player?*(BYTE**)(player+172):nullptr;BYTE* node=unit?*(BYTE**)(unit+4):nullptr;
    if(!node)return sample;
    BYTE* managers[2]={cooperativeQaVisible,cooperativeQaAuthority};
    for(int side=0;side<2;++side)for(int seat=0;managers[side]&&seat<4;++seat)
        if(*(BYTE**)(managers[side]+28+seat*4)==player){sample.seat=seat;sample.side=side;}
    float scratch[3]={};float* position=((float* (__thiscall*)(void*,void*))(*(void***)node)[108/4])(node,scratch);
    if(!position)return sample;
    sample.position={position[0],position[1],position[2]};sample.valid=reborn::cooperativeqa::finite(sample.position);
    sample.health=~**(int**)(unit+132);sample.state220=*(int*)(player+220);
    sample.action292=*(int*)(unit+292);sample.mode128=*(int*)(unit+128);
    sample.gate436=*(float*)(player+436);sample.gate444=*(float*)(player+444);sample.gate460=*(float*)(player+460);
    sample.flag364=unit[364];sample.flag328=player[328];
    sample.movementX=*(float*)(player+204);sample.movementZ=*(float*)(player+208);
    sample.timer224=*(float*)(player+224);sample.timer308=*(float*)(player+308);sample.timer324=*(float*)(player+324);
    sample.ground=cooperativeQaReadNativeGround(unit);
    return sample;
}
static void cooperativeQaEvasionChangeStage(CooperativeQaEvasionStage next,
        const CooperativeQaSpecialSnapshot& sample,float clock,DWORD now,const char* reason) {
    fprintf(logfile,"COOPQA special-phase seat=%d cycle=%u previous=%s stage=%s previousSamples=%u clock=%.4f state220=%d action292=%d supported=%d failed=%d reason=%s keyboardOnly=1 tick=%lu ms=%lu readOnly=1\n",
        localProfile.pvpSeat,cooperativeQaEvasionCycle,cooperativeQaEvasionStageName(cooperativeQaEvasionStage),
        cooperativeQaEvasionStageName(next),cooperativeQaEvasionStageSamples,clock,sample.state220,sample.action292,
        cooperativeQaEvasionSupported,cooperativeQaEvasionFailed,reason,now,now-cooperativeQaNaturalStart);fflush(logfile);
    cooperativeQaEvasionStage=next;cooperativeQaEvasionStageClock=clock;cooperativeQaEvasionStageSamples=0;
    if(next==CooperativeQaEvasionStage::Done){cooperativeQaEvasionDoneClock=clock;
        if(cooperativeQaEvasionAutomatic()&&cooperativeQaEvasionAutoCommitted){
            fprintf(logfile,"COOPQA special-auto-end seat=%d episode=%u clock=%.4f state220=%d action292=%d failed=%d reason=%s tick=%lu inputOnly=1\n",
                localProfile.pvpSeat,cooperativeQaEvasionCycle,clock,sample.state220,sample.action292,cooperativeQaEvasionFailed,reason,now);fflush(logfile);
        }
        cooperativeQaEvasionAutoCommitted=false;cooperativeQaEvasionCorridor={};
    }
}
static void cooperativeQaEvasionLogAutomaticBegin(const CooperativeQaSpecialSnapshot& sample,
        reborn::cooperativeqa::Point origin,float yaw,float pitch,float clock,DWORD now,bool enabled) {
    const auto& wanted=cooperativeQaEvasionAutoMovement;const auto& context=cooperativeQaEvasionAutoContext;
    fprintf(logfile,"COOPQA special-auto-begin seat=%d episode=%u clock=%.4f enabled=%d supported=1 origin=%.4f,%.4f,%.4f yaw=%.3f pitch=%.3f target=%lu distance=%.3f health=%d state220=%d action292=%d moving=%d,%d,%d,%d prepareSamples=%u settledSamples=%u nativeMovement=%.4f,0.0000,%.4f contextGroundClipped=%d groundKnown=%d ground1C=%u ground44=%u tick=%lu inputOnly=1\n",
        localProfile.pvpSeat,cooperativeQaEvasionCycle,clock,enabled,origin.x,origin.y,origin.z,yaw,pitch,
        context.target,context.distance,sample.health,sample.state220,sample.action292,
        wanted.forward,wanted.backward,wanted.left,wanted.right,cooperativeQaEvasionStageSamples,cooperativeQaEvasionSettledSamples,
        sample.movementX,sample.movementZ,context.groundClipped,sample.ground.known,(unsigned)sample.ground.query1C,(unsigned)sample.ground.query44,now);fflush(logfile);
}
static reborn::cooperativeqa::Input cooperativeQaEvasionDirection() {
    if(cooperativeQaEvasionAutomatic())return cooperativeQaEvasionAutoMovement;
    reborn::cooperativeqa::Input input{};input.valid=true;
    input.left=cooperativeQaEvasionCycle==0;input.right=cooperativeQaEvasionCycle==1;
    input.forward=cooperativeQaEvasionCycle==2;input.backward=cooperativeQaEvasionCycle==3;return input;
}
static bool cooperativeQaEvasionProbeInput(reborn::cooperativeqa::Input& output,BYTE* manager,BYTE* player,
        reborn::cooperativeqa::Point origin,float yaw,DWORD now,bool keyboardPoll) {
    using namespace reborn::cooperativeqa;
    if(cooperativeQaEvasionMode==CooperativeQaEvasionMode::Off||cooperativeQaEvasionMode==CooperativeQaEvasionMode::AutoOff)return false;
    output={};output.valid=true;
    float clock=manager?*(float*)(manager+396):-1;CooperativeQaSpecialSnapshot sample=cooperativeQaReadSpecial(player);
    if(!std::isfinite(clock)||clock<0||!sample.valid)return true;
    bool automatic=cooperativeQaEvasionAutomatic();
    bool active=cooperativeQaEvasionMode==CooperativeQaEvasionMode::Probe||automatic;
    if(automatic){output=cooperativeQaEvasionAutoContext;output.forward=output.backward=output.left=output.right=false;
        output.fire=output.reload=output.evade=false;output.mouseX=output.mouseY=0;
        // This stage replaces ordinary movement. Its guard result must not
        // inherit a diagnostic from that previous decision.
        output.groundClipped=false;output.recovery=false;}
    bool transitionReady=sample.action292!=14&&sample.action292!=10&&sample.mode128==0&&sample.flag364==0;
    if(cooperativeQaEvasionStage==CooperativeQaEvasionStage::Done)return false;
    if(keyboardPoll){
        if(cooperativeQaEvasionStageClock<0)cooperativeQaEvasionStageClock=clock;
        float elapsed=clock-cooperativeQaEvasionStageClock;
        bool sampled=cooperativeQaEvasionStageSamples>=2;
        auto change=[&](CooperativeQaEvasionStage next,const char* reason){cooperativeQaEvasionChangeStage(next,sample,clock,now,reason);};
        auto fail=[&](const char* reason){cooperativeQaEvasionFailed=true;if(automatic)++cooperativeQaEvasionAutoFaults;
            change(CooperativeQaEvasionStage::RecoverRelease,reason);};
        switch(cooperativeQaEvasionStage){
        case CooperativeQaEvasionStage::Prepare:{
            bool settled=settledAutomaticEvasion(cooperativeQaEvasionPreparePositionValid,origin,
                cooperativeQaEvasionPreparePosition,sample.movementX,sample.movementZ,sample.ground);
            cooperativeQaEvasionSettledSamples=settled?cooperativeQaEvasionSettledSamples+1:0;
            cooperativeQaEvasionPreparePosition=origin;cooperativeQaEvasionPreparePositionValid=true;
            bool gates=std::isfinite(sample.gate436)&&std::isfinite(sample.gate444)&&std::isfinite(sample.gate460)&&
                sample.gate436<=0&&sample.gate444<=0&&sample.gate460<=0;
            bool withinTrigger=cooperativeQaEvasionAutoTriggerUntilClock<0||clock<=cooperativeQaEvasionAutoTriggerUntilClock;
            if(sampled&&elapsed>=.25f&&cooperativeQaEvasionSettledSamples>=2&&gates&&transitionReady&&withinTrigger&&
               automaticEvasionEligible(cooperativeQaEvasionAutoContext,sample.health,sample.state220,sample.mode128,
                   sample.flag364,sample.action292,*(float*)(player+292),clock,-1,(unsigned)localProfile.pvpSeat,sample.ground)){
                Input wanted=supportedAutomaticEvasion(origin,yaw,cooperativeQaStaticTriangles.data(),cooperativeQaStaticTriangles.size(),
                    ((cooperativeQaEvasionAutoSequence+(unsigned)localProfile.pvpSeat)%2)==0);
                Point direction=nativeMovementDirection(wanted,yaw);
                auto corridor=wanted.valid?planEvasionCorridor(origin,direction,cooperativeQaStaticTriangles.data(),cooperativeQaStaticTriangles.size()):EvasionCorridor{};
                if(corridor.valid){
                    cooperativeQaEvasionAutoMovement=wanted;cooperativeQaEvasionCorridor=corridor;
                    cooperativeQaEvasionCycle=++cooperativeQaEvasionAutoSequence;cooperativeQaEvasionAutoLastClock=clock;
                    cooperativeQaEvasionAutoCommitted=true;cooperativeQaEvasionSupported=true;
                    cooperativeQaEvasionLogAutomaticBegin(sample,origin,yaw,*(float*)(player+292),clock,now,true);
                    change(CooperativeQaEvasionStage::Enter,"automatic-movement-settled");
                }
            }
            if(cooperativeQaEvasionStage==CooperativeQaEvasionStage::Prepare&&sampled&&(elapsed>=2.f||!withinTrigger)){
                cooperativeQaEvasionAutoLastClock=clock;
                change(CooperativeQaEvasionStage::Done,"automatic-preparation-canceled");
            }
            break;
        }
        case CooperativeQaEvasionStage::Idle:
            if(sampled&&elapsed>=.8f+(float)localProfile.pvpSeat*.15f){
                Input wanted=cooperativeQaEvasionDirection();Point direction=nativeMovementDirection(wanted,yaw);
                cooperativeQaEvasionSupported=supportedEvasion(origin,direction,cooperativeQaStaticTriangles.data(),cooperativeQaStaticTriangles.size());
                if(!cooperativeQaEvasionSupported)fail("unsupported-corridor");
                else if(!active||(sample.state220==0&&transitionReady))change(CooperativeQaEvasionStage::Enter,"idle-sampled");
                else if(elapsed>=4.f)fail("unexpected-idle-state");
            }break;
        case CooperativeQaEvasionStage::Enter:
            if(sampled&&elapsed>=.18f)change(CooperativeQaEvasionStage::EnterRelease,"press-sampled");break;
        case CooperativeQaEvasionStage::EnterRelease:
            if(sampled&&elapsed>=(automatic?.45f:.9f)&&(!active||(sample.state220==1&&transitionReady))){
                Input wanted=cooperativeQaEvasionDirection();Point direction=nativeMovementDirection(wanted,yaw);
                float remaining=0;
                cooperativeQaEvasionSupported=automatic?supportedRemainingEvasion(cooperativeQaEvasionCorridor,origin,direction,
                    cooperativeQaStaticTriangles.data(),cooperativeQaStaticTriangles.size(),remaining):
                    supportedEvasion(origin,direction,cooperativeQaStaticTriangles.data(),cooperativeQaStaticTriangles.size());
                if(!cooperativeQaEvasionSupported)fail("unsupported-move-corridor");
                else{
                    change(CooperativeQaEvasionStage::Move,"entry-animation-ended");
                    fprintf(logfile,"COOPQA special-probe seat=%d pulse=%u supported=1 origin=%.4f,%.4f,%.4f direction=%.4f,%.4f,%.4f yaw=%.3f moving=%d,%d,%d,%d clock=%.4f state220=%d action292=%d corridorMetres=8 moveSeconds=%.2f automatic=%d planOrigin=%.4f,%.4f,%.4f planDirection=%.4f,%.4f,%.4f remainingMetres=%.4f tick=%lu ms=%lu inputOnly=1\n",
                        localProfile.pvpSeat,cooperativeQaEvasionCycle,origin.x,origin.y,origin.z,direction.x,direction.y,direction.z,
                        yaw,wanted.forward,wanted.backward,wanted.left,wanted.right,clock,sample.state220,sample.action292,
                        automatic?.4f:.65f,automatic,cooperativeQaEvasionCorridor.origin.x,cooperativeQaEvasionCorridor.origin.y,
                        cooperativeQaEvasionCorridor.origin.z,cooperativeQaEvasionCorridor.direction.x,cooperativeQaEvasionCorridor.direction.y,
                        cooperativeQaEvasionCorridor.direction.z,automatic?remaining:8.f,now,now-cooperativeQaNaturalStart);fflush(logfile);
                }
            }else if(elapsed>=4.f)fail("entry-not-observed");break;
        case CooperativeQaEvasionStage::Move:
            if(sampled&&elapsed>=(automatic?.4f:.65f))change(CooperativeQaEvasionStage::MoveRelease,"direction-sampled");break;
        case CooperativeQaEvasionStage::MoveRelease:
            if(sampled&&elapsed>=(automatic?.4f:.7f)&&(!active||(sample.state220==1&&transitionReady)))change(CooperativeQaEvasionStage::Exit,"direction-released");
            else if(elapsed>=4.f)fail("move-state-not-ready");break;
        case CooperativeQaEvasionStage::Exit:
            if(sampled&&elapsed>=.18f)change(CooperativeQaEvasionStage::ExitRelease,"exit-press-sampled");break;
        case CooperativeQaEvasionStage::ExitRelease:
            if(sampled&&elapsed>=(automatic?.35f:.5f)&&(!active||(sample.state220==0&&transitionReady)))change(CooperativeQaEvasionStage::Rest,"normal-state-observed");
            else if(elapsed>=4.f)fail("exit-not-observed");break;
        case CooperativeQaEvasionStage::Rest:
            if(sampled&&elapsed>=.2f){
                if(automatic)change(CooperativeQaEvasionStage::Done,"automatic-cycle-complete");
                else if(cooperativeQaEvasionCycle==3)change(CooperativeQaEvasionStage::Done,"four-cycles-complete");
                else{++cooperativeQaEvasionCycle;change(CooperativeQaEvasionStage::Idle,"next-cycle");}
            }break;
        case CooperativeQaEvasionStage::RecoverRelease:
            if(sampled&&elapsed>=.9f){
                if(!active||(sample.state220==0&&transitionReady))change(CooperativeQaEvasionStage::Done,"failed-probe-normal-state");
                else if(transitionReady&&cooperativeQaEvasionRecoveryAttempts<3){++cooperativeQaEvasionRecoveryAttempts;change(CooperativeQaEvasionStage::RecoverExit,"recovery-exit");}
            }break;
        case CooperativeQaEvasionStage::RecoverExit:
            if(sampled&&elapsed>=.18f)change(CooperativeQaEvasionStage::RecoverRelease,"recovery-release");break;
        case CooperativeQaEvasionStage::Done:break;
        }
        if(cooperativeQaEvasionStage==CooperativeQaEvasionStage::Done)return false;
        ++cooperativeQaEvasionStageSamples;
    }
    bool moving=cooperativeQaEvasionStage==CooperativeQaEvasionStage::Move;
    bool corridorSupported=true;float corridorRemaining=-1;
    Point requestedDirection{};
    if(moving){Input directionKeys=cooperativeQaEvasionDirection();
        output.forward=directionKeys.forward;output.backward=directionKeys.backward;output.left=directionKeys.left;output.right=directionKeys.right;
        Point direction=nativeMovementDirection(output,yaw);
        requestedDirection=direction;
        corridorSupported=automatic?supportedRemainingEvasion(cooperativeQaEvasionCorridor,origin,direction,
            cooperativeQaStaticTriangles.data(),cooperativeQaStaticTriangles.size(),corridorRemaining):
            supportedEvasion(origin,direction,cooperativeQaStaticTriangles.data(),cooperativeQaStaticTriangles.size());
        if(!corridorSupported){
            output.forward=output.backward=output.left=output.right=false;output.groundClipped=true;
        }
    }
    output.evade=active&&(cooperativeQaEvasionStage==CooperativeQaEvasionStage::Enter||cooperativeQaEvasionStage==CooperativeQaEvasionStage::Exit||
                         cooperativeQaEvasionStage==CooperativeQaEvasionStage::RecoverExit);
    if(keyboardPoll){fprintf(logfile,"COOPQA special-poll seat=%d cycle=%u stage=%s sample=%u clock=%.4f position=%.4f,%.4f,%.4f state220=%d action292=%d nativeMovement=%.4f,0.0000,%.4f deliveredE=%d moving=%d,%d,%d,%d groundClipped=%d corridorSupported=%d remainingMetres=%.4f requestedDirection=%.4f,%.4f,%.4f settledSamples=%u groundKnown=%d ground1C=%u ground44=%u thread=%lu tick=%lu ms=%lu keyboardOnly=1 inputOnly=1\n",
        localProfile.pvpSeat,cooperativeQaEvasionCycle,cooperativeQaEvasionStageName(cooperativeQaEvasionStage),cooperativeQaEvasionStageSamples,
        clock,origin.x,origin.y,origin.z,sample.state220,sample.action292,sample.movementX,sample.movementZ,
        output.evade,output.forward,output.backward,output.left,output.right,
        output.groundClipped,corridorSupported,corridorRemaining,requestedDirection.x,requestedDirection.y,requestedDirection.z,
        cooperativeQaEvasionSettledSamples,
        sample.ground.known,(unsigned)sample.ground.query1C,(unsigned)sample.ground.query44,
        GetCurrentThreadId(),now,now-cooperativeQaNaturalStart);fflush(logfile);}
    return true;
}
static bool cooperativeQaEvasionTryAutomatic(reborn::cooperativeqa::Input& input,BYTE* manager,BYTE* player,
        reborn::cooperativeqa::Point origin,DWORD now,bool keyboardPoll) {
    using namespace reborn::cooperativeqa;
    if(!keyboardPoll||!cooperativeQaEvasionAutomatic()||cooperativeQaEvasionStage!=CooperativeQaEvasionStage::Done||
       cooperativeQaEvasionAutoFaults>=2||!manager)return false;
    float clock=*(float*)(manager+396),yaw=*(float*)(player+296),pitch=*(float*)(player+292);
    CooperativeQaSpecialSnapshot sample=cooperativeQaReadSpecial(player);
    if((cooperativeQaEvasionAutoTriggerUntilClock>=0&&clock>cooperativeQaEvasionAutoTriggerUntilClock)||
       !std::isfinite(sample.gate436)||!std::isfinite(sample.gate444)||!std::isfinite(sample.gate460)||
       sample.gate436>0||sample.gate444>0||sample.gate460>0)return false;
    if(!sample.valid||!automaticEvasionEligible(input,sample.health,sample.state220,sample.mode128,sample.flag364,
       sample.action292,pitch,clock,cooperativeQaEvasionAutoLastClock,(unsigned)localProfile.pvpSeat,sample.ground))return false;
    Input wanted=supportedAutomaticEvasion(origin,yaw,cooperativeQaStaticTriangles.data(),cooperativeQaStaticTriangles.size(),
        ((cooperativeQaEvasionAutoSequence+(unsigned)localProfile.pvpSeat)%2)==0);
    bool enabled=cooperativeQaEvasionMode==CooperativeQaEvasionMode::Auto;
    if(!wanted.valid){
        if(cooperativeQaEvasionAutoRejectedClock<0||clock-cooperativeQaEvasionAutoRejectedClock>=2.f){
            cooperativeQaEvasionAutoRejectedClock=clock;
            fprintf(logfile,"COOPQA special-auto-candidate seat=%d clock=%.4f enabled=%d supported=0 target=%lu distance=%.3f state220=%d tick=%lu inputOnly=1\n",
                localProfile.pvpSeat,clock,enabled,input.target,input.distance,sample.state220,now);fflush(logfile);
        }return false;
    }
    cooperativeQaEvasionSupported=true;cooperativeQaEvasionFailed=false;cooperativeQaEvasionRecoveryAttempts=0;
    cooperativeQaEvasionAutoMovement=wanted;cooperativeQaEvasionAutoContext=input;
    cooperativeQaEvasionAutoCommitted=false;cooperativeQaEvasionCorridor={};cooperativeQaEvasionSettledSamples=0;
    cooperativeQaEvasionPreparePositionValid=false;
    if(!enabled){
        cooperativeQaEvasionAutoLastClock=clock;cooperativeQaEvasionCycle=++cooperativeQaEvasionAutoSequence;
        cooperativeQaEvasionDoneClock=clock;cooperativeQaEvasionLogAutomaticBegin(sample,origin,yaw,pitch,clock,now,false);return false;
    }
    cooperativeQaEvasionCycle=cooperativeQaEvasionAutoSequence+1;
    fprintf(logfile,"COOPQA special-auto-prepare seat=%d candidate=%u clock=%.4f target=%lu distance=%.3f nativeMovement=%.4f,0.0000,%.4f contextGroundClipped=%d groundKnown=%d ground1C=%u ground44=%u tick=%lu inputOnly=1\n",
        localProfile.pvpSeat,cooperativeQaEvasionCycle,clock,input.target,input.distance,sample.movementX,sample.movementZ,input.groundClipped,
        sample.ground.known,(unsigned)sample.ground.query1C,(unsigned)sample.ground.query44,now);fflush(logfile);
    cooperativeQaEvasionDoneClock=-1;
    cooperativeQaEvasionChangeStage(CooperativeQaEvasionStage::Prepare,sample,clock,now,"automatic-release-movement");
    return cooperativeQaEvasionProbeInput(input,manager,player,origin,yaw,now,true);
}
static void cooperativeQaEvasionCancelDead(BYTE* manager,BYTE* player,DWORD now,bool keyboardPoll) {
    if(!keyboardPoll||!cooperativeQaEvasionAutomatic()||cooperativeQaEvasionStage==CooperativeQaEvasionStage::Done||!manager)return;
    CooperativeQaSpecialSnapshot sample=cooperativeQaReadSpecial(player);float clock=*(float*)(manager+396);
    cooperativeQaEvasionChangeStage(CooperativeQaEvasionStage::Done,sample,clock,now,"native-player-dead");
}
static void cooperativeQaEvasionTraceKey(const BYTE* keyboard,DWORD now) {
    bool down=keyboard&&keyboard[0x12]!=0;if(down==cooperativeQaEvasionKeyDown)return;
    cooperativeQaEvasionKeyDown=down;cooperativeQaEvasionInputEvent=cooperativeQaNextTraceEvent();
    fprintf(logfile,"COOPQA event id=%lu type=input-edge key=evade edge=%s seat=%d scanCode=18 thread=%lu tick=%lu inputOnly=1\n",
        cooperativeQaEvasionInputEvent,down?"down":"up",localProfile.pvpSeat,GetCurrentThreadId(),now);fflush(logfile);
}
static unsigned char __fastcall cooperativeQaEvasionInputQuery(BYTE* controls,void*,unsigned index) {
    unsigned char result=cooperativeQaOriginalInputQuery(controls,index);DWORD now=GetTickCount();
    if(index==9u&&cooperativeQaNaturalPve&&
       (result||(int)result!=cooperativeQaEvasionLastQueryValue||(DWORD)(now-cooperativeQaEvasionLastQuery)>=1000u)){
        cooperativeQaEvasionLastQuery=now;cooperativeQaEvasionLastQueryValue=(int)result;
        if(result)cooperativeQaSpecialQueryEvent=cooperativeQaNextTraceEvent();
        DWORD raw[9]={};BYTE* records=controls?*(BYTE**)(controls+8):nullptr;
        unsigned count=controls?*(unsigned*)(controls+16):0;bool valid=records&&count>9u&&count<256u;
        if(valid)memcpy(raw,records+9u*36u,sizeof(raw));
        fprintf(logfile,"COOPQA special-query seat=%d control=9 rising=%u queryEvent=%lu deliveredE=%d inputEvent=%lu recordValid=%d record=%08lX,%08lX,%08lX,%08lX,%08lX,%08lX,%08lX,%08lX,%08lX thread=%lu tick=%lu readOnly=1\n",
            localProfile.pvpSeat,(unsigned)result,cooperativeQaSpecialQueryEvent,cooperativeQaEvasionKeyDown,cooperativeQaEvasionInputEvent,valid,
            raw[0],raw[1],raw[2],raw[3],raw[4],raw[5],raw[6],raw[7],raw[8],GetCurrentThreadId(),now);fflush(logfile);
    }
    return result;
}
static DWORD __fastcall cooperativeQaSpecialDispatch(BYTE* system,void*) {
    CooperativeQaSpecialScope previous=cooperativeQaSpecialScope;DWORD event=cooperativeQaNextTraceEvent(),now=GetTickCount();
    cooperativeQaSpecialScope={event,0,localProfile.pvpSeat};
    fprintf(logfile,"COOPQA special-dispatch event=%lu phase=begin seat=%d system=%p queryEvent=%lu deliveredE=%d inputEvent=%lu queryAgeMs=%lu thread=%lu tick=%lu readOnly=1\n",
        event,localProfile.pvpSeat,system,cooperativeQaSpecialQueryEvent,cooperativeQaEvasionKeyDown,
        cooperativeQaEvasionInputEvent,now-cooperativeQaEvasionLastQuery,GetCurrentThreadId(),now);fflush(logfile);
    DWORD result=cooperativeQaOriginalSpecialDispatch(system);
    fprintf(logfile,"COOPQA special-dispatch event=%lu phase=end seat=%d returned=%lu thread=%lu tick=%lu readOnly=1\n",
        event,localProfile.pvpSeat,result,GetCurrentThreadId(),GetTickCount());fflush(logfile);
    cooperativeQaSpecialScope=previous;return result;
}
static DWORD cooperativeQaObserveSpecialAction(BYTE* object,BYTE* command,int first,int second,
        CooperativeQaNativeSpecialAction original,const char* side) {
    bool special=command&&*(WORD*)(command+4)==2104&&command[24]==13;
    if(!special)return original(object,command,first,second);
    CooperativeQaSpecialScope previous=cooperativeQaSpecialScope;DWORD event=cooperativeQaNextTraceEvent();
    cooperativeQaSpecialScope.actionEvent=event;cooperativeQaSpecialScope.actor=command[16];
    fprintf(logfile,"COOPQA special-action event=%lu phase=begin observer=%s seat=%d actor=%u code=2104 kind=13 dispatchEvent=%lu object=%p command=%p args=%d,%d thread=%lu tick=%lu readOnly=1\n",
        event,side,localProfile.pvpSeat,(unsigned)command[16],previous.dispatchEvent,object,command,first,second,
        GetCurrentThreadId(),GetTickCount());fflush(logfile);
    DWORD result=original(object,command,first,second);
    fprintf(logfile,"COOPQA special-action event=%lu phase=end observer=%s seat=%d actor=%d returned=%lu thread=%lu tick=%lu readOnly=1\n",
        event,side,localProfile.pvpSeat,cooperativeQaSpecialScope.actor,result,GetCurrentThreadId(),GetTickCount());fflush(logfile);
    cooperativeQaSpecialScope=previous;return result;
}
static DWORD __fastcall cooperativeQaSpecialAuthority(BYTE* object,void*,BYTE* command,int first,int second) {
    return cooperativeQaObserveSpecialAction(object,command,first,second,cooperativeQaOriginalSpecialAuthority,"authority");
}
static DWORD __fastcall cooperativeQaSpecialVisible(BYTE* object,void*,BYTE* command,int first,int second) {
    return cooperativeQaObserveSpecialAction(object,command,first,second,cooperativeQaOriginalSpecialVisible,"visible");
}
static DWORD __fastcall cooperativeQaSpecialState(BYTE* player,void*,float argument) {
    if(!cooperativeQaSpecialScope.dispatchEvent&&!cooperativeQaSpecialScope.actionEvent)return cooperativeQaOriginalSpecialState(player,argument);
    DWORD event=cooperativeQaNextTraceEvent();CooperativeQaSpecialSnapshot before=cooperativeQaReadSpecial(player);
    DWORD result=cooperativeQaOriginalSpecialState(player,argument);CooperativeQaSpecialSnapshot after=cooperativeQaReadSpecial(player);
    fprintf(logfile,"COOPQA special-state event=%lu seat=%d actor=%d side=%d player=%p dispatchEvent=%lu actionEvent=%lu argument=%.3f valid=%d beforePosition=%.4f,%.4f,%.4f afterPosition=%.4f,%.4f,%.4f beforeState220=%d afterState220=%d beforeAction292=%d afterAction292=%d beforeMode128=%d afterMode128=%d beforeFlag364=%u afterFlag364=%u beforeFlag328=%u afterFlag328=%u beforeTimer224=%.4f afterTimer224=%.4f beforeTimer308=%.4f afterTimer308=%.4f beforeTimer324=%.4f afterTimer324=%.4f beforeGate436=%.4f afterGate436=%.4f beforeGate444=%.4f afterGate444=%.4f beforeGate460=%.4f afterGate460=%.4f beforeGroundKnown=%d beforeGround1C=%u beforeGround44=%u afterGroundKnown=%d afterGround1C=%u afterGround44=%u returned=%lu thread=%lu tick=%lu readOnly=1\n",
        event,localProfile.pvpSeat,before.seat,before.side,player,cooperativeQaSpecialScope.dispatchEvent,cooperativeQaSpecialScope.actionEvent,
        argument,before.valid&&after.valid,before.position.x,before.position.y,before.position.z,after.position.x,after.position.y,after.position.z,
        before.state220,after.state220,before.action292,after.action292,before.mode128,after.mode128,before.flag364,after.flag364,
        before.flag328,after.flag328,before.timer224,after.timer224,before.timer308,after.timer308,before.timer324,after.timer324,
        before.gate436,after.gate436,before.gate444,after.gate444,before.gate460,after.gate460,
        before.ground.known,(unsigned)before.ground.query1C,(unsigned)before.ground.query44,
        after.ground.known,(unsigned)after.ground.query1C,(unsigned)after.ground.query44,
        result,GetCurrentThreadId(),GetTickCount());fflush(logfile);return result;
}
static void cooperativeQaEvasionSample(BYTE* manager,DWORD now) {
    if(!manager||!cooperativeQaNaturalPve||cooperativeQaEvasionMode==CooperativeQaEvasionMode::Off||
       (DWORD)(now-cooperativeQaEvasionLastSample)<80u)return;
    if(cooperativeQaEvasionDoneClock>=0&&*(float*)(manager+396)>cooperativeQaEvasionDoneClock+6.f)return;
    BYTE* player=manager?*(BYTE**)(manager+28+localProfile.pvpSeat*4):nullptr;CooperativeQaSpecialSnapshot sample=cooperativeQaReadSpecial(player);
    if(!sample.valid)return;cooperativeQaEvasionLastSample=now;
    fprintf(logfile,"COOPQA evade-motion seat=%d player=%p side=%d position=%.4f,%.4f,%.4f clock=%.4f health=%d state220=%d action292=%d nativeMovement=%.4f,0.0000,%.4f mode128=%d flag364=%u flag328=%u timer224=%.4f timer308=%.4f timer324=%.4f deliveredE=%d inputEvent=%lu queryEvent=%lu moving=%d,%d,%d,%d yaw=%.3f cycle=%u stage=%s groundKnown=%d ground1C=%u ground44=%u tick=%lu ms=%lu readOnly=1\n",
        localProfile.pvpSeat,player,sample.side,sample.position.x,sample.position.y,sample.position.z,*(float*)(manager+396),sample.health,
        sample.state220,sample.action292,sample.movementX,sample.movementZ,sample.mode128,sample.flag364,sample.flag328,sample.timer224,sample.timer308,sample.timer324,
        cooperativeQaEvasionKeyDown,cooperativeQaEvasionInputEvent,cooperativeQaSpecialQueryEvent,
        cooperativeQaNaturalLastInput.forward,cooperativeQaNaturalLastInput.backward,cooperativeQaNaturalLastInput.left,
        cooperativeQaNaturalLastInput.right,*(float*)(player+296),cooperativeQaEvasionCycle,cooperativeQaEvasionStageName(cooperativeQaEvasionStage),
        sample.ground.known,(unsigned)sample.ground.query1C,(unsigned)sample.ground.query44,now,now-cooperativeQaNaturalStart);fflush(logfile);
}
