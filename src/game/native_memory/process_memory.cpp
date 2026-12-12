#include "native_memory/process_memory.h"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "live_host_state/memory_query_timing.h"
#include <cstring>
namespace native_memory {
namespace {
bool fail(std::string& e,const char* text){e=text;return false;}
// SEH keeps a page that becomes unreadable between the query and the copy from crashing the host.
std::uint32_t copy_seh(std::uintptr_t p,void* out,std::size_t n)noexcept{__try{std::memcpy(out,reinterpret_cast<const void*>(p),n);return 0;}__except(EXCEPTION_EXECUTE_HANDLER){return GetExceptionCode();}}
}
bool ProcessMemory::copy(std::uintptr_t p,void* out,std::size_t n,std::string& e){if(!p||!n||p>UINTPTR_MAX-(n-1))return fail(e,"error: native placement UI memory range invalid");MEMORY_BASIC_INFORMATION page{};if(!mt2mp::game::live_host_state::apply_timing::virtual_query(reinterpret_cast<const void*>(p),&page,sizeof(page),mt2mp::game::live_host_state::apply_timing::Part::QueryPlacement)||page.State!=MEM_COMMIT||(page.Protect&(PAGE_GUARD|PAGE_NOACCESS))||n>page.RegionSize||p-std::uintptr_t(page.BaseAddress)>page.RegionSize-n)return fail(e,"error: native placement UI page unreadable");auto code=copy_seh(p,out,n);if(code){e="error: native placement UI read SEH="+std::to_string(code);return false;}return true;}
}
