// Crash reporting: when a thread faults, or C++ terminates, write what
// happened to the end of hut.log so a crash on hardware can be traced back
// to the code. Addresses are also given relative to the module base so they
// can be looked up in the ELF with addr2line.

#include "core/crash.hpp"

#include "core/log.hpp"

#include <switch.h>

#include <cstdio>
#include <cstdlib>
#include <exception>
#include <string>
#include <typeinfo>

extern "C" {
// The handler runs on this stack (libounce runtime/exception.s).
alignas(16) u8 __nx_exception_stack[0x8000];
u64 __nx_exception_stack_size = sizeof(__nx_exception_stack);
void __libnx_exception_handler(ThreadExceptionDump* ctx);
}

namespace hut::crash {

namespace {

u64 s_moduleBase = 0;

bool readable(u64 address)
{
    MemoryInfo info {};
    u32 page = 0;
    if (R_FAILED(svcQueryMemory(&info, &page, address)))
        return false;
    return (info.perm & Perm_R) && info.type != MemType_Unmapped;
}

u64 relative(u64 address) { return address >= s_moduleBase ? address - s_moduleBase : address; }

const char* describe(u32 desc)
{
    switch (desc) {
    case ThreadExceptionDesc_InstructionAbort: return "instruction abort";
    case ThreadExceptionDesc_MisalignedPC:     return "misaligned PC";
    case ThreadExceptionDesc_MisalignedSP:     return "misaligned SP";
    case ThreadExceptionDesc_SError:           return "SError";
    case ThreadExceptionDesc_BadSVC:           return "bad SVC";
    case ThreadExceptionDesc_Trap:             return "trap";
    case ThreadExceptionDesc_Other:            return "data abort or other";
    default:                                   return "unknown";
    }
}

void terminateHandler()
{
    const char* what = "no active exception";
    std::string text;
    if (std::exception_ptr current = std::current_exception()) {
        try {
            std::rethrow_exception(current);
        } catch (const std::exception& e) {
            text = std::string(typeid(e).name()) + ": " + e.what();
            what = text.c_str();
        } catch (...) {
            what = "non-standard exception";
        }
    }
    log::line("CRASH: std::terminate (%s)", what);
    abort();
}

} // namespace

void install()
{
    MemoryInfo info {};
    u32 page = 0;
    if (R_SUCCEEDED(svcQueryMemory(&info, &page, (u64)&install)))
        s_moduleBase = info.addr;
    log::line("Module base 0x%010llx", (unsigned long long)s_moduleBase);
    std::set_terminate(terminateHandler);
}

} // namespace hut::crash

using namespace hut;

void __libnx_exception_handler(ThreadExceptionDump* ctx)
{
    const u64 pc = ctx->pc.x, lr = ctx->lr.x;
    log::line("CRASH: %s (desc 0x%x) esr=0x%08x far=0x%010llx", crash::describe(ctx->error_desc), ctx->error_desc,
              ctx->esr, (unsigned long long)ctx->far.x);
    log::line("  pc=0x%010llx (+0x%llx) lr=0x%010llx (+0x%llx) sp=0x%010llx", (unsigned long long)pc,
              (unsigned long long)crash::relative(pc), (unsigned long long)lr, (unsigned long long)crash::relative(lr),
              (unsigned long long)ctx->sp.x);
    for (int i = 0; i < 29; i += 4) {
        char line[160];
        int at = 0;
        for (int j = i; j < i + 4 && j < 29; j++)
            at += snprintf(line + at, sizeof(line) - at, " x%-2d=0x%016llx", j, (unsigned long long)ctx->cpu_gprs[j].x);
        log::line(" %s", line);
    }
    // Frame-pointer backtrace.
    u64 fp = ctx->fp.x;
    for (int depth = 0; depth < 24 && fp && (fp & 15) == 0 && crash::readable(fp) && crash::readable(fp + 8); depth++) {
        const u64* frame = (const u64*)fp;
        const u64 ret    = frame[1];
        if (!ret)
            break;
        log::line("  #%02d 0x%010llx (+0x%llx)", depth, (unsigned long long)ret,
                  (unsigned long long)crash::relative(ret));
        if (frame[0] <= fp)
            break;
        fp = frame[0];
    }
    log::line("CRASH: end of report");
    log::close();
    svcReturnFromException(MAKERESULT(Module_Libnx, LibnxError_ShouldNotHappen));
}
