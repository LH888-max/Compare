#include "explorer_command.h"
#include "shell_ext_guids.h"

#include <atomic>

namespace {
std::atomic<long> g_dllRefCount{0};
HMODULE g_moduleHandle = nullptr;
} // namespace

namespace shell_ext {

void dllAddRef()
{
    g_dllRefCount.fetch_add(1, std::memory_order_relaxed);
}

void dllRelease()
{
    g_dllRefCount.fetch_sub(1, std::memory_order_acq_rel);
}

HMODULE dllModuleHandle()
{
    return g_moduleHandle;
}

} // namespace shell_ext

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ulReasonForCall, LPVOID)
{
    if (ulReasonForCall == DLL_PROCESS_ATTACH) {
        g_moduleHandle = hModule;
        DisableThreadLibraryCalls(hModule);
    }
    return TRUE;
}

STDAPI DllCanUnloadNow()
{
    return (g_dllRefCount.load(std::memory_order_acquire) == 0) ? S_OK : S_FALSE;
}

STDAPI DllGetClassObject(REFCLSID rclsid, REFIID riid, LPVOID* ppv)
{
    if (!ppv) {
        return E_POINTER;
    }
    *ppv = nullptr;
    if (rclsid != shell_ext::kClsidCompareRootCommand) {
        return CLASS_E_CLASSNOTAVAILABLE;
    }
    auto* factory = new shell_ext::CompareClassFactory();
    const HRESULT hr = factory->QueryInterface(riid, ppv);
    factory->Release();
    return hr;
}
