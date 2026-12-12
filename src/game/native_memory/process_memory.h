#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
namespace native_memory {
// Read-only view of memory. Implementations report an unreadable range through the error text.
class Memory { public: virtual ~Memory()=default; virtual bool copy(std::uintptr_t,void*,std::size_t,std::string&)=0; };
// Reads the current process after checking that the page is committed and readable.
class ProcessMemory final: public Memory { public: bool copy(std::uintptr_t,void*,std::size_t,std::string&) override; };
}
