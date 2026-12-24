namespace {
namespace intervention=interventions;
struct InterventionSample {Local local;intervention::Actor selected;a::InterventionProof proof;a::Ledger money;};
// An absent actor is a valid result: Ban removes the subscriber's character.
bool intervention_sample(Runtime& r,const a::Context& context,const a::Binding& binding,const intervention::Target& target,InterventionSample& out,std::string& error){
    out={};if(!intervention::valid(target))return fail(error,"Intervention target family/key invalid");
    a::ManagementState state;if(!read(r,context,binding,out.local,state,out.money,error))return false;
    intervention::Census census;if(!intervention::census(context,binding,census,error))return false;
    out.proof.target=target;const auto found=std::find_if(census.actors.begin(),census.actors.end(),[&](const auto& actor){return actor.target==target;});
    if(found==census.actors.end()){error.clear();return true;}
    out.selected=*found;uint8_t dead=2,on_map=2;
    if(!at(r,found->object,0x4ac,dead,error)||dead>1||!at(r,found->object,0x368,on_map,error)||on_map>1)return fail(error,error.empty()?"Intervention actor flags outside boolean domain":error);
    out.proof.present=true;out.proof.dead=dead;out.proof.on_map=on_map;error.clear();return true;
}
}
