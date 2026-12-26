#include "terrain_heights.h"
#include <intrin.h>
#include <gl/GL.h>
namespace mt2mp::game::ui_region_runtime {
namespace {
std::string processor_name(){
    std::array<int,4> words{};std::array<char,49> name{};__cpuid(words.data(),int(0x80000000));
    if(unsigned(words[0])<0x80000004u)return "unknown";
    for(int leaf=0;leaf<3;++leaf){__cpuid(words.data(),int(0x80000002u+unsigned(leaf)));std::memcpy(name.data()+leaf*16,words.data(),16);}
    std::string out=name.data();while(!out.empty()&&out.back()==' ')out.pop_back();return out;
}
std::string graphics_text(GLenum name){const auto* value=reinterpret_cast<const char*>(glGetString(name));return value?value:"unavailable";}
}
json start_diagnostic(){
    constexpr size_t object_limit=8000;
    json out={{"processor",processor_name()},{"graphics",graphics_text(GL_RENDERER)},{"graphics_driver",graphics_text(GL_VERSION)},
        {"ground_heights",terrain_heights::status()},{"scenery_columns",{"region","uid","category","variant","position_x_bits","position_y_bits","position_z_bits",
            "rotation_x_bits","rotation_y_bits","rotation_z_bits","rotation_w_bits","scale_x_bits","scale_y_bits","scale_z_bits","height_over_ground_bits"}}};
    json rows=json::array();std::string error;size_t total=0;
    auto* r=published.load(std::memory_order_acquire);uintptr_t map=0;region_saved_identity::Index index;
    const auto field=[&](uintptr_t object,size_t offset,auto& value,std::string& cause){return at(*r,object,offset,value,cause);};
    if(!r)error="region runtime is not enabled";
    else if(at(*r,r->image,0x13eb8c0,map,error)&&region_saved_identity::capture(r->image,map,map+0x1c0,index,field,error)){
        std::sort(index.saved.begin(),index.saved.end());
        for(const auto& [id,receiver]:index.saved){
            LocalView view;if(!read(*r,id,receiver,view,error,true,object_limit))break;
            total+=view.scenery_diagnostic.total;
            for(const auto& [uid,row]:view.scenery_diagnostic.rows){
                if(rows.size()>=object_limit)break;
                json line={id,uid,row.category,row.variant};for(const auto bits:row.pose)line.push_back(bits);line.push_back(row.height[5]);
                rows.push_back(std::move(line));
            }
        }
    }
    if(!error.empty())LOG_WARN("[Snapshot] Scenery poses for the start diagnostic are incomplete: {}",error);
    out["scenery"]=std::move(rows);out["scenery_total"]=total;out["scenery_error"]=error;return out;
}
}
