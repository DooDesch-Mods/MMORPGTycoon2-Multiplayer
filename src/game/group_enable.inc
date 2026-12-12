bool enable(std::string& e){
    if(installed)return true;if(install_attempted){e="Group previous hook installation failed: "+install_cause;return false;}install_attempted=true;
    auto* r=published.load(std::memory_order_acquire);
    if(!r||!r->image||r->thread!=GetCurrentThreadId()){e=install_cause="Group hook requires bound Mainthread";return false;}
    struct Guard{uintptr_t rva;std::array<uint8_t,16> bytes;};
    const Guard guards[]={{0x27be60,{0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x55,0x57,0x56,0x53,0x48,0x83,0xec,0x28}},
        {0x4d5460,{0x48,0x89,0x91,0x70,0x01,0x00,0x00,0xc3,0x0f,0x1f,0x84,0x00,0x00,0x00,0x00,0x00}},
        {0x4d5ec0,{0x48,0x89,0x91,0x78,0x01,0x00,0x00,0x48,0x8b,0x52,0x70,0x48,0x39,0x91,0x70,0x01}},
        {0x2d9000,{0x41,0x54,0x55,0x57,0x56,0x53,0x48,0x83,0xec,0x20,0x80,0xb9,0xd1,0x00,0x00,0x00}},
        {0x2d8fe0,{0x48,0x8b,0x02,0x48,0x89,0x81,0xc8,0x00,0x00,0x00,0x0f,0xb6,0x42,0x08,0x88,0x81}},
        {0x4d4ef0,{0x53,0x48,0x83,0xec,0x20,0x48,0x89,0xcb,0xe8,0x13,0xfd,0xff,0xff,0xba,0x40,0x02}},
        {0x481f60,{0x53,0x45,0x31,0xc0,0x48,0x85,0xc9,0x74,0x31,0x48,0x83,0x3d,0x67,0xb4,0x5b,0x01}}};
    for(const auto& guard:guards){std::array<uint8_t,16> actual{};
        if(!r->memory.read(r->image+guard.rva,actual.data(),actual.size(),e)){install_cause=e;return false;}
        std::string original;
        if(!mt2mp::hooks::framework::verify_original_bytes(r->image+guard.rva,actual.data(),guard.bytes.data(),guard.bytes.size(),original)){
            e=install_cause="Group original helper entry differs RVA="+std::to_string(guard.rva)+" original="+original;return false;}}
    struct Hook{uintptr_t rva;void* entry;void** original;};
    const Hook hooks[]{{0x2daac0,reinterpret_cast<void*>(&group_entry),reinterpret_cast<void**>(&original_group)},
        {0x2d9400,reinterpret_cast<void*>(&ungroup_entry),reinterpret_cast<void**>(&original_ungroup)},
        {0x2d9d40,reinterpret_cast<void*>(&single_entry),reinterpret_cast<void**>(&original_single)}};
    for(const auto& hook:hooks){const auto result=MH_CreateHook(reinterpret_cast<void*>(r->image+hook.rva),hook.entry,hook.original);
        if(result!=MH_OK||!*hook.original){e=install_cause="Group hook create RVA="+std::to_string(hook.rva)+" status="+std::to_string(result)+" "+mt2mp::hooks::framework::process_backend().error();return false;}}
    if(!mt2mp::hooks::enable_prepared_routes(r->image,hooks,"Group hook",e)){install_cause=e;return false;}
    installed=true;return true;
}
