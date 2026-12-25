#include "member_drain.h"
#include <iostream>
#include <memory>
#include <stdexcept>
using namespace mt2mp::action_session;
namespace tc=mt2mp::action_session::tick_commands;
namespace {
int checks=0;
void need(bool ok,const std::string& why){++checks;if(!ok)throw std::runtime_error(why);}
const char* world="11111111-1111-4111-8111-111111111111";
using Drain=tc::MemberDrain;
struct Net;
// One player: the real tick queue and drain, with a counter in place of the world.
struct Player {
    Net& net;uint64_t id;uint8_t members;
    tc::Queue queue;Drain drain;
    uint64_t completed=0;uint8_t held=0;bool blocked=false,busy=false,gone=false,released=false;
    int refuse=0;Drain::Applied refusal=Drain::Applied::Refused;
    std::string failure;
    Player(Net& owner,uint64_t peer,uint8_t mask);
    tc::Config config(uint8_t mask)const{
        tc::Config out;out.context={91,id,1,mask,id==1?Role::Host:Role::Client,world};
        out.observe=[this]{tc::state_digest::Digest digest;digest.present=1;digest.values[0]=completed+1;return digest;};
        return out;
    }
    Drain::View view()const;
    void consume();
    void service();
};
struct Net {
    struct Mail {uint64_t from,to,at;std::variant<tc::Batch,tc::Receipt,tc::wire::MemberControl> value;};
    std::deque<Mail> mail;uint64_t now=1000;uint64_t delay=40;
    std::vector<std::unique_ptr<Player>> players;
    std::vector<std::string> lines;
    explicit Net(int count){const auto mask=uint8_t((1u<<count)-1);for(int i=1;i<=count;++i)players.push_back(std::make_unique<Player>(*this,uint64_t(i),mask));}
    Player& at(uint64_t id){return *players.at(size_t(id-1));}
    void post(uint64_t from,uint64_t to,decltype(Mail::value) value){
        for(auto& player:players)if(player->id!=from&&!player->gone&&(!to||to==player->id)&&(from==1||player->id==1))mail.push_back({from,player->id,now+delay,value});
    }
    // One frame: deliver, serve every player, and let the Host hand out one tick.
    void frame(bool seal=true){
        now+=16;std::string error;
        while(!mail.empty()&&mail.front().at<=now){
            const auto item=mail.front();mail.pop_front();auto& target=at(item.to);
            if(target.gone||(at(item.from).gone&&item.to==1))continue;
            if(const auto* batch=std::get_if<tc::Batch>(&item.value))need(target.queue.admit(item.from,*batch,error)==tc::Admission::Accepted,error);
            else if(const auto* receipt=std::get_if<tc::Receipt>(&item.value))need(target.queue.acknowledge(item.from,*receipt,error),error);
            else if(!target.drain.receive(item.from,std::get<tc::wire::MemberControl>(item.value),target.view(),error))target.failure=error;
        }
        for(auto& player:players)if(!player->gone&&player->failure.empty())player->service();
        auto& host=at(1);
        if(seal&&!host.drain.holds_ticks()&&host.queue.state().in_flight<tc::Queue::in_flight_limit){
            tc::Batch batch;need(host.queue.seal(batch,error),error);post(1,0,batch);
        }
        for(auto& player:players)if(!player->gone&&player->failure.empty())player->consume();
    }
    void leave(uint64_t id){
        at(id).gone=true;auto& host=at(1);
        host.held=uint8_t((host.held?host.held:host.members)&~(1u<<(id-1)));
    }
    bool until(const std::function<bool()>& done,int frames=2000){while(frames--){if(done())return true;frame();}return done();}
};
Player::Player(Net& owner,uint64_t peer,uint8_t mask):net(owner),id(peer),members(mask),
    queue(config(mask),[](const tc::Input&,std::string&){return true;}),
    drain({[this](uint64_t to,tc::wire::MemberPhase phase,uint64_t tick,uint8_t remaining,std::string&){
        // The real codec refuses a control that adds members or loses the Host.
        const tc::wire::MemberControl value{91,tick,world,phase,remaining};std::vector<uint8_t> bytes;std::string error;
        need(tc::wire::encode({members,value},bytes,error),error);net.post(id,to,value);return true;
    },[this](uint8_t remaining){return queue.drained(remaining);},
    [this](uint8_t remaining,uint64_t tick,std::string& cause){
        if(refuse){--refuse;cause="the game is busy";return refusal;}
        need(tick==completed,"member list changed away from the agreed tick");
        if(!queue.retain(remaining,cause))return Drain::Applied::Failed;
        members=remaining;held=held==remaining?uint8_t(0):held;return Drain::Applied::Yes;
    },[this]{released=true;held=0;},
    [this](const char*,const std::string& text){net.lines.push_back(std::to_string(id)+": "+text);}}){}
Drain::View Player::view()const{
    Drain::View out;const auto state=queue.state();
    out.members=members;out.own=uint8_t(id);out.held=held;out.completed_tick=completed;out.assigned_tick=state.next_assignment_tick-1;
    out.now=net.now;out.blocked=blocked;out.busy=busy;return out;
}
void Player::service(){std::string error;if(!drain.service(view(),error))failure=error.empty()?"no cause":error;}
void Player::consume(){
    std::string error;const auto state=queue.state();
    if(state.next_tick==state.next_assignment_tick)return;
    tc::Receipt receipt;
    need(queue.consume(state.next_tick,[](std::string&){return true;},[](const tc::Assigned&,std::string&){return Outcome::Confirmed;},
        [](uint64_t,std::string&){return Outcome::Confirmed;},receipt,error),error);
    completed=receipt.tick;if(id!=1)net.post(id,1,receipt);
}
bool settled(Net& net,uint8_t mask){
    for(auto& player:net.players)if(!player->gone&&(player->members!=mask||player->drain.phase()!=Drain::Phase::Idle))return false;
    return true;
}
void goes_on(Net& net,uint8_t mask,const char* name){
    const auto before=net.at(1).completed;
    for(int i=0;i<300;++i)net.frame();
    need(net.at(1).completed>=before+290,std::string(name)+": the Host stopped");
    for(auto& player:net.players)if(!player->gone){
        need(player->failure.empty()&&!player->released,std::string(name)+": "+player->failure);
        need(player->members==mask&&player->completed+10>=net.at(1).completed,std::string(name)+": a player fell behind");
    }
    need(net.at(1).queue.state().in_flight<20&&net.at(1).queue.state().digest_agreed_tick+20>net.at(1).completed,std::string(name)+": confirmations stay open");
}
}
int main()try{
    std::string error;
    {   // Two players, one leaves: the Host plays on alone.
        Net net(2);for(int i=0;i<50;++i)net.frame();
        net.leave(2);const auto left=net.now;
        need(net.until([&]{return settled(net,1);}),"the lone Host did not go on");
        need(net.now-left<=200,"the lone Host waited for nobody");goes_on(net,1,"lone Host");
    }
    {   // Four players over a slow line: one leaves while ticks are on their way.
        Net net(4);net.delay=120;for(int i=0;i<80;++i)net.frame();
        net.leave(3);const auto left=net.now;
        need(net.until([&]{return settled(net,11);}),"three players did not go on");
        need(net.now-left<=1000,"going on took longer than a few round trips");goes_on(net,11,"three players");
        // The next one leaves later.
        net.leave(2);need(net.until([&]{return settled(net,9);}),"two players did not go on");goes_on(net,9,"two players");
    }
    {   // A second player leaves while the first departure is still being settled.
        Net net(4);net.delay=120;for(int i=0;i<40;++i)net.frame();
        net.leave(4);for(int i=0;i<3;++i)net.frame();
        need(net.at(1).drain.phase()==Drain::Phase::Draining,"drain did not start");
        net.leave(2);need(net.until([&]{return settled(net,5);}),"double departure did not settle");goes_on(net,5,"double departure");
    }
    {   // ... and after the Host already uses the smaller list.
        Net net(3);net.delay=120;for(int i=0;i<40;++i)net.frame();
        net.leave(3);need(net.until([&]{return net.at(1).drain.phase()==Drain::Phase::Committed;}),"Host never committed");
        net.leave(2);need(net.until([&]{return settled(net,1);}),"departure after the commit blocked the Host");goes_on(net,1,"departure after commit");
    }
    {   // A busy save only delays; a refusal and a lasting save load the world again without any change.
        Net net(3);for(int i=0;i<40;++i)net.frame();
        net.at(1).refuse=5;net.at(1).refusal=Drain::Applied::Busy;net.leave(3);
        need(net.until([&]{return settled(net,3);}),"short save blocked the session");goes_on(net,3,"short save");
        for(int kind=0;kind<4;++kind){
            Net other(3);for(int i=0;i<40;++i)other.frame();
            if(kind==0)other.at(1).refuse=1;
            if(kind==1)other.at(1).busy=true;
            if(kind==2)other.at(2).blocked=true;
            if(kind==3)other.at(2).busy=true;
            other.leave(3);const auto left=other.now;
            need(other.until([&]{return other.at(1).released&&other.at(2).drain.phase()==Drain::Phase::Idle;}),"obstacle kept the players waiting");
            need(other.now-left<=Drain::drain_limit_ms+500,"obstacle was noticed too late");
            need(other.at(1).members==7&&other.at(2).members==7&&other.at(1).failure.empty()&&other.at(2).failure.empty(),"obstacle changed a member list");
        }
    }
    {   // The Host already went on, so a Client that cannot follow ends its session with the cause.
        Net net(3);for(int i=0;i<40;++i)net.frame();
        net.at(2).refuse=1;net.leave(3);
        need(net.until([&]{return !net.at(2).failure.empty();}),"refusing Client went on");
        need(net.at(2).failure.find("the game is busy")!=std::string::npos,"refusal lost its cause");
    }
    {   // Leaving or reloading Hosts leave the departure to that path; a join does the same.
        Net net(2);for(int i=0;i<10;++i)net.frame();
        net.at(1).blocked=true;net.leave(2);net.frame();need(net.at(1).released&&!net.at(1).drain.holds_ticks(),"leaving Host kept a departure");
        Net join(3);for(int i=0;i<10;++i)join.frame();
        join.leave(3);join.frame();join.at(1).held=0;join.frame();
        need(join.at(1).released&&join.at(1).members==7,"a joining player did not end the drain");
    }
    {   // Announcements that do not fit the running session.
        Net net(3);for(int i=0;i<20;++i)net.frame();
        auto& client=net.at(2);using P=tc::wire::MemberPhase;
        const auto tick=client.completed+1;
        need(!client.drain.receive(3,{91,tick,world,P::Drain,3},client.view(),error),"another Client announced a departure");
        need(!client.drain.receive(1,{91,tick,world,P::Drain,5},client.view(),error),"announcement removed its receiver");
        need(!client.drain.receive(1,{91,tick,world,P::Drain,7},client.view(),error),"announcement without a departure accepted");
        need(!client.drain.receive(1,{91,client.completed-1,world,P::Drain,3},client.view(),error),"announcement of a past tick accepted");
        need(!client.drain.receive(1,{91,tick,world,P::Commit,3},client.view(),error),"commit without a confirmation accepted");
        need(client.drain.receive(1,{91,tick,world,P::Cancel,3},client.view(),error)&&!client.released,"late cancel changed an idle player");
        need(net.at(1).drain.receive(2,{91,tick,world,P::Ready,3},net.at(1).view(),error),"late confirmation ended the session");
    }
    {   // The queue itself refuses an early change.
        Net net(3);net.delay=200;for(int i=0;i<30;++i)net.frame();
        auto& host=net.at(1).queue;
        need(!host.drained(3)&&!host.retain(3,error)&&!host.state().locked,"members changed before every confirmation");
        need(!host.retain(6,error)&&!host.retain(7,error)&&!host.retain(15,error),"member list without a departure accepted");
    }
    {   // Input without a tick waits for the smaller session; a departed player's input disappears without a gap.
        Net net(3);for(int i=0;i<30;++i)net.frame();
        auto& host=net.at(1).queue;
        const auto time=[&](uint64_t peer){
            tc::TimeRequest request;request.peer=peer;request.sequence=1;request.observed_revision=0;
            return tc::Input{91,world,request};
        };
        net.leave(3);
        need(net.until([&]{return net.at(1).drain.phase()==Drain::Phase::Draining;}),"drain did not start");
        tc::Assigned assigned;const auto before=host.state().assigned_order;
        for(const uint64_t peer:{3,1,2})need(host.offer(peer,time(peer),assigned,error)==tc::Admission::Accepted,error);
        need(assigned.order==before+3,"input was not assigned");
        need(net.until([&]{return settled(net,3);}),"waiting input blocked the smaller session");
        need(host.offer(2,time(2),assigned,error)==tc::Admission::Duplicate&&assigned.order==before+2,"remaining input lost its place");
        goes_on(net,3,"waiting input");
        need(host.state().completed_order==before+2&&net.at(2).queue.state().completed_order==before+2,"waiting input was not executed once");
    }
    {   // A Client that confirmed follows the Host even when it wants to leave now.
        Net net(3);net.delay=120;for(int i=0;i<40;++i)net.frame();
        net.leave(3);need(net.until([&]{return net.at(1).drain.phase()==Drain::Phase::Committed;}),"Host never committed");
        net.at(2).blocked=true;need(net.until([&]{return settled(net,3);}),"confirmed Client broke its promise");
        need(net.at(1).failure.empty()&&net.at(2).failure.empty(),"late wish to leave ended the session");
    }
    std::cout<<checks<<" member drain checks passed\n";return 0;
}catch(const std::exception& failure){std::cerr<<"FAILED: "<<failure.what()<<'\n';return 1;}
