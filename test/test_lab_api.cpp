#include "mt2mp/lab/api.h"
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>
#include <stdexcept>

using namespace mt2mp::lab::api;

unsigned checks=0;
void require(bool value,const std::string& cause){++checks;if(!value)throw std::runtime_error(cause+" (check "+std::to_string(checks)+")");}

struct Harness{
    bool open=true;
    std::vector<std::string> log;
    Registry registry{[this]{return open;},[this](Level level,const std::string& text){
        log.push_back(std::string(level==Level::Error?"E ":level==Level::Warn?"W ":"I ")+text);}};
    bool logged(const std::string& part,char level=0) const{
        for(const auto& line:log)if(line.find(part)!=std::string::npos&&(!level||line[0]==level))return true;
        return false;
    }
};

std::string read_file(const std::string& path){
    std::ifstream stream(path,std::ios::binary);
    if(!stream)throw std::runtime_error("cannot read "+path);
    std::ostringstream text;text<<stream.rdbuf();
    // A checkout with CRLF conversion must not make the schema file look stale.
    auto content=text.str();
    for(size_t at=content.find("\r\n");at!=std::string::npos;at=content.find("\r\n",at))content.erase(at,1);
    return content;
}

void declared_operations(){
    std::set<std::string> names;
    for(const auto& spec:specs()){
        require(names.insert(spec.name).second,"operation name is unique: "+spec.name);
        require(!spec.name.empty()&&spec.name.find_first_not_of("abcdefghijklmnopqrstuvwxyz_")==std::string::npos,"operation name uses lowercase letters and underscores: "+spec.name);
        require(!spec.doc.empty(),"operation has a description: "+spec.name);
        std::set<std::string> fields;
        for(const auto& field:spec.fields){
            require(fields.insert(field.name).second,"field name is unique in "+spec.name);
            require(!field.doc.empty(),"field has a description: "+spec.name+"."+field.name);
            if(field.type==Type::Integer)require(field.min<=field.max,"integer bounds ordered: "+field.name);
        }
        // The lab API replaces pixel input: no operation takes a screen coordinate.
        for(const auto& field:spec.fields)require(field.name!="x"&&field.name!="y","no pixel coordinate argument in "+spec.name);
    }
    for(const char* name:{"api_describe","ui_list","ui_state","ui_click","tool_select","state_world","state_session","state_digest","state_tool"})
        require(find_spec(name)!=nullptr,std::string("operation declared: ")+name);
    require(find_spec("ui_click")->kind==Kind::Act&&find_spec("tool_select")->kind==Kind::Act,"press operations are actions");
    for(const char* name:{"ui_list","ui_state","state_world","state_session","state_digest","state_tool"})
        require(find_spec(name)->kind==Kind::Read,std::string("state operation is a read: ")+name);
}

void argument_validation(){
    const Spec& click=*find_spec("ui_click");
    const std::string token="0b6b3c9e-3a51-4a39-9d7e-3d8c2f6a9b11";
    std::string error;
    require(validate(click,{{"id","bar:Edit/tab:Buildings"},{"token",token}},error),"valid arguments pass");
    require(!validate(click,json::array(),error)&&error.find("object")!=std::string::npos,"arguments must be an object");
    require(!validate(click,{{"id","a"}},error)&&error.find("requires token")!=std::string::npos,"missing required field is named");
    require(!validate(click,{{"id","a"},{"token",token},{"x",3}},error)&&error.find("no argument x")!=std::string::npos,"unknown field is refused");
    require(!validate(click,{{"id",7},{"token",token}},error)&&error.find("string")!=std::string::npos,"wrong type is refused");
    require(!validate(click,{{"id",""},{"token",token}},error),"empty string is refused");
    require(!validate(click,{{"id",std::string(257,'a')},{"token",token}},error),"overlong string is refused");

    const Spec& select=*find_spec("tool_select");
    require(validate(select,{{"family","Buildings"},{"token",token},{"slot",4}},error),"family and slot pass");
    require(validate(select,{{"family","NPCs"},{"token",token}},error),"any tab name passes; the game refuses an absent tab");
    require(!validate(select,{{"family",5},{"token",token}},error),"a family that is not text is refused");
    require(!validate(select,{{"family","Buildings"},{"token",token},{"slot",-1}},error),"slot below the bound is refused");
    require(!validate(select,{{"family","Buildings"},{"token",token},{"slot",256}},error),"slot above the bound is refused");
    require(!validate(select,{{"family","Buildings"},{"token",token},{"slot",1.5}},error)&&error.find("integer")!=std::string::npos,"fractional slot is refused");

    const Spec& list=*find_spec("ui_list");
    require(validate(list,json::object(),error),"optional fields may be absent");
    require(validate(list,{{"bar","Edit"},{"visible_only",true}},error),"optional fields pass");
    require(!validate(list,{{"visible_only","yes"}},error)&&error.find("boolean")!=std::string::npos,"boolean type is checked");
    require(!validate(*find_spec("state_world"),{{"id","a"}},error),"a read without fields takes no argument");
}

void gate(){
    Harness harness;
    int calls=0;
    for(const auto& spec:specs())
        harness.registry.bind(spec.name,[&](const json&,json& result,std::string&){++calls;result["confirmed"]=true;return true;});
    require(harness.registry.unbound().empty(),"every declared operation is bound");

    harness.open=false;
    for(const auto& spec:specs()){
        json response={{"id","kept"}};
        json args=json::object();
        const auto outcome=harness.registry.dispatch(spec.name,args,response);
        require(outcome==Outcome::NotLab,"closed gate hides "+spec.name);
        require(response==json({{"id","kept"}}),"closed gate leaves the response untouched: "+spec.name);
    }
    require(calls==0,"no handler ran behind a closed gate");
    require(harness.log.empty(),"a closed gate logs nothing");

    harness.open=true;
    json response=json::object();
    require(harness.registry.dispatch("capture_snapshot",json::object(),response)==Outcome::NotLab,"a foreign operation is left to the mailbox");
    require(response.empty(),"a foreign operation leaves the response untouched");
    require(harness.registry.dispatch("state_world",json::object(),response)==Outcome::Handled&&calls==1,"open gate runs the handler once");
    require(response.at("ok")==true&&response.at("result").at("schema")=="mt2.lab.state_world/1","result names its schema");
    require(harness.registry.is_lab_operation("ui_list")&&!harness.registry.is_lab_operation("read_pointer"),"operation membership");
    require(harness.registry.is_read("ui_list")&&!harness.registry.is_read("ui_click")&&!harness.registry.is_read("capture_snapshot"),"read operations are known by kind");
}

void dispatch_results(){
    Harness harness;
    harness.registry.bind("state_world",[](const json&,json& result,std::string&){result["loaded"]=true;return true;});
    harness.registry.bind("state_tool",[](const json&,json&,std::string&)->bool{throw std::runtime_error("memory gone");});
    harness.registry.bind("state_session",[](const json&,json& result,std::string&){result["partial"]=1;return false;});
    harness.registry.bind("state_digest",[](const json&,json& result,std::string& error){result["tick"]=4;error="digest unreadable";return false;});
    harness.registry.bind("ui_click",[](const json&,json& result,std::string&){result["pressed"]=true;return true;});
    harness.registry.bind("tool_select",[](const json&,json& result,std::string&){result["confirmed"]=false;result["pending"]=true;return true;});
    harness.registry.bind("ui_list",[](const json&,json&,std::string&){return true;});

    const std::string token="0b6b3c9e-3a51-4a39-9d7e-3d8c2f6a9b11";
    json response=json::object();
    harness.registry.dispatch("state_world",json::object(),response);
    require(response.at("ok")==true&&response.at("result").at("loaded")==true&&!response.contains("error"),"a read succeeds without an error");

    response=json::object();
    harness.registry.dispatch("state_world",{{"extra",1}},response);
    require(response.at("ok")==false&&response.at("error").at("code")=="LAB_ARGS_INVALID","invalid arguments end in LAB_ARGS_INVALID");
    require(harness.logged("refused",'W'),"a refused request is logged as a warning");

    response=json::object();
    harness.registry.dispatch("state_tool",json::object(),response);
    require(response.at("ok")==false&&response.at("error").at("code")=="LAB_EXCEPTION"&&response.at("error").at("message")=="memory gone","a throwing handler becomes LAB_EXCEPTION with its cause");
    require(harness.logged("threw: memory gone",'E'),"a throwing handler is logged as an error");

    response=json::object();
    harness.registry.dispatch("state_session",json::object(),response);
    require(response.at("error").at("code")=="LAB_OPERATION_FAILED"&&response.at("error").at("message").get<std::string>().find("without a cause")!=std::string::npos,"a failure without a cause says so");
    require(response.at("result").at("partial")==1,"a failed operation keeps its partial result");

    response=json::object();
    harness.registry.dispatch("state_digest",json::object(),response);
    require(response.at("error").at("message")=="digest unreadable"&&response.at("result").at("tick")==4,"the handler's cause and state reach the caller");

    response=json::object();
    harness.registry.dispatch("ui_click",{{"id","bar:Edit/tab:Network"},{"token",token}},response);
    require(response.at("ok")==false&&response.at("error").at("code")=="LAB_UNCONFIRMED_RESULT","an action without confirmed is rejected");
    require(response.at("result").at("pressed")==true,"the rejected action still shows what it did");
    require(harness.logged("no confirmed flag",'E'),"the missing flag is logged as an error");

    response=json::object();
    harness.registry.dispatch("tool_select",{{"family","Network"},{"token",token}},response);
    require(response.at("ok")==true&&response.at("result").at("confirmed")==false,"an accepted but unconfirmed action is ok with confirmed=false");
    require(harness.logged("completed confirmed=false",'I'),"an action logs its success and whether it was confirmed");

    response=json::object();
    harness.registry.dispatch("ui_list",json::object(),response);
    require(!harness.logged("ui_list completed"),"a read does not log every call");

    response=json::object();
    harness.registry.dispatch("ui_state",{{"id","a"}},response);
    require(response.at("error").at("code")=="LAB_NOT_BOUND","a declared operation without a handler is reported");
}

void binding(){
    Harness harness;
    const Handler noop=[](const json&,json&,std::string&){return true;};
    require(!harness.registry.bind("not_declared",noop)&&harness.logged("undeclared",'E'),"a handler for an undeclared operation is refused and logged");
    require(harness.registry.bind("state_world",noop),"first binding is accepted");
    int second=0;
    require(!harness.registry.bind("state_world",[&](const json&,json&,std::string&){++second;return true;})&&harness.logged("bound twice",'E'),"binding twice is refused and logged");
    json response=json::object();
    harness.registry.dispatch("state_world",json::object(),response);
    require(second==0,"the first handler stays");
    require(harness.registry.unbound().size()==specs().size()-1,"unbound lists the rest");
}

// tools/mcp/lab_api_ops.json is the schema the MCP server builds its tools from.
void published_schema(const std::string& path){
    const auto expected=describe().dump(2)+"\n";
    require(read_file(path)==expected,"tools/mcp/lab_api_ops.json is stale; run test_lab_api --dump <path>");
    const auto parsed=json::parse(expected);
    require(parsed.at("ops").size()==specs().size(),"published schema has every operation");
    require(parsed.at("schema_version")==1,"schema version");
}

int main(int argc,char** argv)try{
    if(argc==3&&std::string(argv[1])=="--dump"){
        std::ofstream(argv[2],std::ios::binary)<<describe().dump(2)<<"\n";
        return 0;
    }
    declared_operations();
    argument_validation();
    gate();
    dispatch_results();
    binding();
    published_schema(LAB_API_OPS_JSON);
    std::cout<<checks<<" lab api cases passed\n";
    return 0;
}catch(const std::exception& cause){std::cerr<<cause.what()<<'\n';return 1;}
