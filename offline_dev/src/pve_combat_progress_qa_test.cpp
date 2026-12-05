#include "pve_combat_progress_qa.h"
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <limits>
using namespace reborn::pveqa;
static unsigned checks;
static void check(bool value,const char* label) {++checks;if(!value){std::fprintf(stderr,"FAIL %s\n",label);std::exit(1);}}
static CombatProgressSample sample(int hp=600,float distance=12,std::uint32_t target=39) {return {target,hp,distance,true};}
static void released(CombatProgressInput input,const char* label) {check(!input.recovery&&!input.suppressFire&&!input.left&&!input.right,label);}
static void sidestep(CombatProgressInput input,bool right,const char* label) {check(input.recovery&&input.suppressFire&&input.right==right&&input.left!=right,label);}
int main() {
    CombatProgress policy;
    released(policy.update(sample(),1000),"new target begins observation");
    released(policy.update(sample(),8999),"no recovery before stall deadline");
    sidestep(policy.update(sample(),9000),true,"exact stall deadline stops fire and sidesteps right");
    check(policy.holdsTarget(39,600),"active recovery keeps its living target eligible for retention");
    check(!policy.holdsTarget(39,0),"active recovery releases a dead target");
    check(!policy.holdsTarget(40,600),"active recovery never retains a different target");
    sidestep(policy.update(sample(),10799),true,"recovery remains bounded until its final millisecond");
    check(policy.holdsTarget(39,600),"target remains retained through the last recovery millisecond");
    released(policy.update(sample(),10800),"exact recovery deadline releases all overrides");
    check(!policy.active,"recovery does not latch");
    check(!policy.holdsTarget(39,600),"released recovery no longer retains the target");
    released(policy.update(sample(),18799),"new firing window has its full budget");
    sidestep(policy.update(sample(),18800),false,"second stalled window alternates left");
    released(policy.update(sample(600,12,40),18801),"target change cancels recovery immediately");
    check(policy.target==40&&policy.windowStartedAt==18801,"target change creates a new observation window");
    released(policy.update(sample(600,12,40),26800),"new target does not inherit stale deadline");
    sidestep(policy.update(sample(600,12,40),26801),true,"new target gets its own bounded recovery");

    CombatProgress rotation;rotation.update(sample(),0);
    sidestep(rotation.update(sample(),8000),true,"first unresolved stall starts bounded recovery");
    released(rotation.update(sample(),9800),"first recovery window ends before another stall count");
    sidestep(rotation.update(sample(),17800),false,"second unresolved stall alternates recovery");
    check(rotation.holdsTarget(39,600),"second recovery still retains the same live target");
    released(rotation.update(sample(),19600),"second recovery window ends cleanly");
    released(rotation.update(sample(),27600),"third unresolved stall releases input while skipping target");
    check(rotation.skipTarget==39&&rotation.stallCount==CombatProgress::maxStallsBeforeSkip,"three bounded stalls trigger a target skip");
    check(!rotation.holdsTarget(39,600),"skipped target is never retained during fallback selection");
    check(rotation.skipActive(27601)&&rotation.skipTarget==39,"stalled target remains skipped during the short window");
    released(rotation.update(sample(600,12,40),27602),"alternative target begins a fresh observation window");
    check(rotation.skipActive(37599)&&rotation.skipTarget==39,"target change preserves the skipped target");
    check(!rotation.skipActive(37600)&&rotation.skipTarget==CombatProgress::invalidTarget,"skip expires after its bounded duration");
    released(rotation.update(sample(),37601),"expired target restarts with a fresh firing window");
    released(rotation.update(sample(),45600),"expired target is not immediately skipped again");
    sidestep(rotation.update(sample(),45601),true,"expired target receives three fresh stall opportunities");

    CombatProgress noAlternative;noAlternative.update(sample(),0);
    noAlternative.update(sample(),8000);noAlternative.update(sample(),9800);
    noAlternative.update(sample(),17800);noAlternative.update(sample(),19600);
    noAlternative.update(sample(),27600);
    noAlternative.clearSkipAndRestart(27601);
    check(noAlternative.skipTarget==CombatProgress::invalidTarget&&noAlternative.stallCount==0,"no alternative clears skip and resets the stall budget");
    released(noAlternative.update(sample(),27602),"fallback target gets a fresh normal observation window");
    released(noAlternative.update(sample(),35600),"fallback target keeps its fresh observation window");
    sidestep(noAlternative.update(sample(),35601),true,"fallback target recovery remains available");

    CombatProgress distance;distance.update(sample(),0);distance.update(sample(),8000);
    released(distance.update(sample(600,11.59f),8001),"real target distance improvement cancels recovery");
    check(!distance.holdsTarget(39,600),"distance progress releases target retention");
    check(!distance.active&&distance.bestDistance==11.59f,"target distance is the only movement progress input");
    released(distance.update(sample(600,11.3f),16000),"subthreshold cumulative approach cannot trigger early");
    sidestep(distance.update(sample(600,11.3f),16001),false,"insufficient target approach eventually recovers");
    released(distance.update(sample(600,11.18f),16002),"small changes accumulate against the best accepted distance");
    CombatProgress orbit;orbit.update(sample(),0);
    released(orbit.update(sample(600,12.2f),7999),"moving farther from target does not certify progress");
    sidestep(orbit.update(sample(600,12),8000),true,"own side movement without distance gain still times out");

    CombatProgress player;player.update(sample(),100);player.update(sample(),8100);
    check(player.observeDamage(39,600,590,0,0,8200)==CombatProgress::Damage::Player,"authority player element zero hit is effective damage");
    check(!player.active,"player damage cancels recovery on the damage callback");
    check(!player.holdsTarget(39,590),"effective damage releases target retention");
    released(player.update(sample(590),8200),"player hit returns normal input immediately");
    released(player.update(sample(590),16199),"effective damage refreshes the complete firing window");
    sidestep(player.update(sample(590),16200),false,"player damage refresh does not disable future recovery");

    for(int element:{127,1}){
        CombatProgress environment;environment.update(sample(),0);environment.update(sample(),8000);
        check(environment.observeDamage(39,600,555,0,element,8100)==CombatProgress::Damage::Other,"nonzero element cannot certify player fire");
        check(!environment.active&&environment.windowStartedAt==0,"assist cancels recovery without refreshing stalled fire");
        released(environment.update(sample(555),8100),"environment damage observes a normal input sample");
        released(environment.update(sample(555),8849),"environment cancellation has a bounded observation interval");
        sidestep(environment.update(sample(555),8850),false,"environment does not indefinitely extend ineffective shooting");
    }
    CombatProgress facility;facility.update(sample(),0);facility.update(sample(),8000);
    check(facility.observeDamage(39,600,590,60,0,8100)==CombatProgress::Damage::Other,"other shooter element zero is not player evidence");
    released(facility.update(sample(590),8849),"other shooter cancels the current recovery");
    sidestep(facility.update(sample(590),8850),false,"other shooter does not renew player effectiveness");
    CombatProgress sampled;sampled.update(sample(),0);sampled.update(sample(),8000);
    released(sampled.update(sample(599),8100),"authority health drop without a damage event cancels recovery");
    check(sampled.windowStartedAt==0,"unattributed HP progress is not active player damage");
    sidestep(sampled.update(sample(599),8850),false,"unattributed HP observation is bounded");

    CombatProgress assists;assists.update(sample(),0);int hp=600;
    for(std::uint32_t now=3000;now<=24000;now+=3000){
        hp-=45;assists.observeDamage(39,hp+45,hp,0,127,now);
        released(assists.update(sample(hp),now),"periodic assist permits immediate normal sample");
        auto input=assists.update(sample(hp),now+750);
        if(now<8000)released(input,"assist before the stall budget does not recover early");
        else if(now<15000)sidestep(input,(now/3000)%2==1,"periodic assists still receive bounded recovery before the skip threshold");
        else {
            released(input,"third ineffective recovery releases input and skips the target");
            check(assists.skipTarget==39&&assists.skipActive(now+750),"periodic assists trigger the bounded target skip");
        }
    }

    CombatProgress stale;stale.update(sample(),0);stale.update(sample(),8000);
    check(stale.observeDamage(40,600,590,0,0,8001)==CombatProgress::Damage::None&&stale.active,"another target hit cannot cancel this recovery");
    check(stale.observeDamage(39,600,600,0,0,8001)==CombatProgress::Damage::None&&stale.active,"zero damage is not progress");
    check(stale.observeDamage(39,600,601,0,0,8001)==CombatProgress::Damage::None&&stale.active,"healing is not damage evidence");
    check(stale.observeDamage(39,600,0,0,0,8001)==CombatProgress::Damage::Player&&!stale.initialized,"native player kill retains attribution and resets all pending recovery");
    check(!stale.holdsTarget(39,0),"dead target cannot remain locked after reset");
    released(stale.input(),"dead target releases mouse and movement overrides");

    for(int hpValue:{1,2,15}){
        CombatProgress low;low.update(sample(hpValue),100);
        sidestep(low.update(sample(hpValue),8100),true,"low positive native HP cannot exempt wall shooting");
        released(low.update(sample(0),8101),"zero authority HP disables recovery");
        check(!low.initialized,"zero HP clears target state");
    }
    for(auto invalid:{CombatProgressSample{},sample(600,-1),sample(600,std::numeric_limits<float>::infinity()),sample(600,std::numeric_limits<float>::quiet_NaN()),sample(600,12,0xffffffffu)}){
        CombatProgress reset;reset.update(sample(),0);reset.update(sample(),8000);
        released(reset.update(invalid,8001),"missing or invalid target resets active recovery");
        check(!reset.initialized&&!reset.active,"invalid input clears state");
    }
    CombatProgress gated;gated.update(sample(),0);gated.update(sample(),8000);
    auto navigation=sample();navigation.eligible=false;
    released(gated.update(navigation,8001),"navigation resupply death or scene gate releases input");
    released(gated.update(sample(),8002),"returning to combat starts a fresh window");
    released(gated.update(sample(),16001),"disabled interval is not charged as ineffective shooting");

    const std::uint32_t origin=0xfffff000u;
    CombatProgress wrap;wrap.update(sample(),origin);
    released(wrap.update(sample(),origin+7999u),"stall budget survives tick wrap");
    sidestep(wrap.update(sample(),origin+8000u),true,"wrapped exact stall deadline begins recovery");
    released(wrap.update(sample(),origin+9800u),"wrapped recovery deadline releases input");
    const std::uint32_t damageOrigin=0xffffd000u;
    CombatProgress damageWrap;damageWrap.update(sample(),damageOrigin);damageWrap.update(sample(),damageOrigin+8000u);
    damageWrap.observeDamage(39,600,555,0,127,0xffffff00u);
    released(damageWrap.update(sample(555),0xffffff00u+749u),"damage observation interval survives wrap");
    sidestep(damageWrap.update(sample(555),0xffffff00u+750u),false,"wrapped observation deadline resumes bounded recovery");
    std::printf("pve-combat-progress: %u checks passed\n",checks);return 0;
}
