#include "mt2mp/lab/api.h"
#include <algorithm>
#include <exception>

namespace mt2mp::lab::api {
namespace {
const char* type_name(Type type){
    switch(type){
    case Type::String:return "string";
    case Type::Integer:return "integer";
    case Type::Boolean:return "boolean";
    }
    return "string";
}
bool fail(std::string& error,const std::string& cause){error=cause;return false;}
}

bool validate(const Spec& spec,const json& args,std::string& error){
    if(!args.is_object())return fail(error,spec.name+" requires an object as arguments");
    for(const auto& [key,value]:args.items()){
        (void)value;
        const bool known=std::any_of(spec.fields.begin(),spec.fields.end(),[&](const Field& f){return f.name==key;});
        if(!known)return fail(error,spec.name+" has no argument "+key);
    }
    for(const auto& field:spec.fields){
        if(!args.contains(field.name)){
            if(field.required)return fail(error,spec.name+" requires "+field.name);
            continue;
        }
        const auto& value=args.at(field.name);
        switch(field.type){
        case Type::String:{
            if(!value.is_string())return fail(error,spec.name+" "+field.name+" requires a string");
            const auto& text=value.get_ref<const std::string&>();
            if(field.values.empty()){
                if(text.empty()||text.size()>256)return fail(error,spec.name+" "+field.name+" requires 1 through 256 characters");
            }else if(std::find(field.values.begin(),field.values.end(),text)==field.values.end())
                return fail(error,spec.name+" "+field.name+" has no value "+text);
            break;
        }
        case Type::Integer:
            if(!value.is_number_integer())return fail(error,spec.name+" "+field.name+" requires an integer");
            if(value.get<int64_t>()<field.min||value.get<int64_t>()>field.max)
                return fail(error,spec.name+" "+field.name+" requires "+std::to_string(field.min)+" through "+std::to_string(field.max));
            break;
        case Type::Boolean:
            if(!value.is_boolean())return fail(error,spec.name+" "+field.name+" requires a boolean");
            break;
        }
    }
    return true;
}

json describe(){
    json ops=json::array();
    for(const auto& spec:specs()){
        json fields=json::array();
        for(const auto& field:spec.fields){
            json entry={{"name",field.name},{"type",type_name(field.type)},{"required",field.required},{"doc",field.doc}};
            if(field.type==Type::String&&!field.values.empty())entry["values"]=field.values;
            if(field.type==Type::Integer){entry["min"]=field.min;entry["max"]=field.max;}
            fields.push_back(std::move(entry));
        }
        ops.push_back({{"name",spec.name},{"kind",spec.kind==Kind::Read?"read":"act"},{"doc",spec.doc},{"fields",std::move(fields)}});
    }
    return {{"schema_version",1},{"ops",std::move(ops)}};
}

const Spec* find_spec(const std::string& name){
    for(const auto& spec:specs())if(spec.name==name)return &spec;
    return nullptr;
}

Registry::Registry(Gate gate,Log log):gate_(std::move(gate)),log_(std::move(log)){}

bool Registry::bind(const std::string& name,Handler handler){
    if(!find_spec(name)){log_(Level::Error,"[LabApi] Handler for undeclared operation "+name+" refused");return false;}
    if(handlers_.contains(name)){log_(Level::Error,"[LabApi] Operation "+name+" bound twice; the first handler stays");return false;}
    handlers_[name]=std::move(handler);
    return true;
}

std::vector<std::string> Registry::unbound() const{
    std::vector<std::string> missing;
    for(const auto& spec:specs())if(!handlers_.contains(spec.name))missing.push_back(spec.name);
    return missing;
}

bool Registry::is_lab_operation(const std::string& op) const{return find_spec(op)!=nullptr;}

bool Registry::is_read(const std::string& op) const{
    const auto* spec=find_spec(op);
    return spec&&spec->kind==Kind::Read;
}

Outcome Registry::dispatch(const std::string& op,const json& args,json& response){
    const auto* spec=find_spec(op);
    // A closed profile and a foreign name look the same: the mailbox continues with its own operations.
    if(!spec||!gate_())return Outcome::NotLab;
    auto refuse=[&](const char* code,const std::string& cause,json result=json::object()){
        response["ok"]=false;
        response["result"]=std::move(result);
        response["error"]={{"code",code},{"message",cause}};
        log_(Level::Warn,"[LabApi] "+op+" refused: "+cause);
        return Outcome::Handled;
    };
    const auto handler=handlers_.find(op);
    if(handler==handlers_.end())return refuse("LAB_NOT_BOUND","Operation "+op+" has no handler in this build");
    std::string error;
    if(!validate(*spec,args,error))return refuse("LAB_ARGS_INVALID",error);
    json result=json::object();
    bool ok=false;
    try{
        ok=handler->second(args,result,error);
    }catch(const std::exception& exception){
        log_(Level::Error,"[LabApi] "+op+" threw: "+exception.what());
        return refuse("LAB_EXCEPTION",exception.what());
    }
    if(!result.is_object())result=json::object();
    result["schema"]="mt2.lab."+op+"/1";
    // An accepted action is not a confirmed result; the caller always gets the flag that tells them apart.
    if(spec->kind==Kind::Act&&(!result.contains("confirmed")||!result.at("confirmed").is_boolean())){
        log_(Level::Error,"[LabApi] "+op+" returned no confirmed flag");
        return refuse("LAB_UNCONFIRMED_RESULT","Action "+op+" returned no confirmed flag",std::move(result));
    }
    if(!ok){
        if(error.empty())error="Operation "+op+" failed without a cause";
        return refuse("LAB_OPERATION_FAILED",error,std::move(result));
    }
    if(spec->kind==Kind::Act)log_(Level::Info,"[LabApi] "+op+" completed confirmed="+(result.at("confirmed").get<bool>()?"true":"false"));
    response["ok"]=true;
    response["result"]=std::move(result);
    return Outcome::Handled;
}
}
