#include "mt2mp/lab/api.h"

namespace mt2mp::lab::api {
namespace {
Field text(std::string name,bool required,std::string doc,std::vector<std::string> values={}){
    Field field;
    field.name=std::move(name);field.type=Type::String;field.required=required;field.doc=std::move(doc);field.values=std::move(values);
    return field;
}
Field integer(std::string name,bool required,std::string doc,int64_t min,int64_t max){
    Field field;
    field.name=std::move(name);field.type=Type::Integer;field.required=required;field.doc=std::move(doc);field.min=min;field.max=max;
    return field;
}
Field flag(std::string name,std::string doc){
    Field field;
    field.name=std::move(name);field.type=Type::Boolean;field.doc=std::move(doc);
    return field;
}
const char* const uuid_doc="Caller-chosen lowercase UUID that names this action; it is used once and its receipt stays readable.";
}

const std::vector<Spec>& specs(){
    static const std::vector<Spec> table={
        {"api_describe",Kind::Read,"Describe every lab API operation: name, kind and typed arguments.",{}},
        {"ui_list",Kind::Read,
            "List the native UI tree: action bars, their tabs, content panes and the controls below them (slots, palette "
            "entries, buttons), each with a stable id, its kind, name, visible, clickable and active flags and its parent id.",
            {text("bar",false,"Only the elements of the action bar with this name."),
             flag("visible_only","Leave out elements that are not visible.")}},
        {"ui_state",Kind::Read,"Read one UI element by its id, as listed by ui_list.",
            {text("id",true,"Element id from ui_list.")}},
        {"ui_click",Kind::Act,
            "Press one UI element by its id through the game's own press path (no pointer coordinates) and read it back. "
            "Supported: action bar tabs. confirmed is true when the element is active afterwards.",
            {text("id",true,"Element id from ui_list."),text("token",true,uuid_doc)}},
        {"ui_raw",Kind::Read,
            "Diagnostic: the first bytes of one UI element's native object as hex, for finding unknown fields.",
            {text("id",true,"Element id from ui_list."),integer("bytes",false,"Bytes to read, default 256.",16,1024)}},
        {"tool_select",Kind::Act,
            "Select a toolbar family (the action bar tab) and report the slots below it. confirmed is true when the "
            "family tab is active and its content is ready.",
            {text("family",true,"Toolbar family.",{"Buildings","Network","Scenery","Terrain","Interact"}),
             text("token",true,uuid_doc),
             integer("slot",false,"Slot index within the family content; reported, not pressed.",0,255)}},
        {"state_world",Kind::Read,
            "The loaded world: ordered phase, snapshot identity, world epoch, generation and tick.",{}},
        {"state_session",Kind::Read,
            "The Multiplayer session: lobby model state and cause, role, ordered phase and peer count.",{}},
        {"state_digest",Kind::Read,
            "The per-tick world digest: tick, agreed tick, mismatch text and the hash of each component.",{}},
        {"state_tool",Kind::Read,
            "The tool state: the active tab of each action bar, the cursor behavior and whether it is the default.",{}},
    };
    return table;
}
}
