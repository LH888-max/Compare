#include "explorer_command.h"
#include "shell_ext_guids.h"

#include <memory>
#include <thread>

#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>

namespace shell_ext {

namespace {

void showSelectLeftNotificationAsync(const std::wstring& selectedPath)
{
    if (activeStateSubKey() != kDefaultExplorerStateSubKey) {
        return;
    }
    wchar_t skipEnv[8] = {};
    if (GetEnvironmentVariableW(L"BFC_SHELLEXT_NO_NOTIFY", skipEnv, static_cast<DWORD>(std::size(skipEnv))) > 0
        && skipEnv[0] == L'1') {
        return;
    }
    const std::wstring displayName = truncateMiddle(extractDisplayName(selectedPath), 42);
    if (displayName.empty()) {
        return;
    }
    const std::wstring lang = readUiLanguage();
    const ShellStrings& s = shellStrings(lang);
    const std::wstring title = s.selectedLeftNotifyTitle;
    const std::wstring body = std::wstring(s.selectedLeftNotifyPrefix)
        + displayName + std::wstring(s.selectedLeftNotifySuffix);
    const std::wstring exePath = resolveCompareExecutablePath(dllModuleHandle());

    dllAddRef();
    try {
        std::thread([title, body, exePath]() {
            struct RefGuard { ~RefGuard() { dllRelease(); } } guard;
            HWND hwnd = CreateWindowExW(
                0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
            if (!hwnd) {
                return;
            }
            HICON appIcon = nullptr;
            if (!exePath.empty()) {
                ExtractIconExW(exePath.c_str(), 0, nullptr, &appIcon, 1);
            }
            NOTIFYICONDATAW nid = {};
            nid.cbSize = sizeof(nid);
            nid.hWnd = hwnd;
            nid.uID = 0x434D50u;
            nid.uFlags = NIF_ICON | NIF_INFO | NIF_TIP;
            nid.hIcon = appIcon ? appIcon : LoadIconW(nullptr, IDI_INFORMATION);
            nid.dwInfoFlags = NIIF_INFO | NIIF_NOSOUND;
            wcsncpy_s(nid.szTip, title.c_str(), _TRUNCATE);
            wcsncpy_s(nid.szInfoTitle, title.c_str(), _TRUNCATE);
            wcsncpy_s(nid.szInfo, body.c_str(), _TRUNCATE);

            if (Shell_NotifyIconW(NIM_ADD, &nid)) {
                Sleep(3800);
                Shell_NotifyIconW(NIM_DELETE, &nid);
            }
            if (appIcon) {
                DestroyIcon(appIcon);
            }
            DestroyWindow(hwnd);
        }).detach();
    } catch (...) {
        dllRelease();
    }
}

HRESULT copyIconLocation(LPWSTR* ppszIcon)
{
    if (!ppszIcon) {
        return E_POINTER;
    }
    *ppszIcon = nullptr;
    const std::wstring exePath = resolveCompareExecutablePath(dllModuleHandle());
    if (exePath.empty()) {
        return E_FAIL;
    }
    const std::wstring iconSpec = exePath + L",0";
    return SHStrDupW(iconSpec.c_str(), ppszIcon);
}

std::vector<std::wstring> extractPathsFromArray(IShellItemArray* psiItemArray)
{
    std::vector<std::wstring> paths;
    if (!psiItemArray) {
        return paths;
    }
    DWORD count = 0;
    if (FAILED(psiItemArray->GetCount(&count)) || count == 0 || count > 4) {
        return paths;
    }
    paths.reserve(count);
    for (DWORD i = 0; i < count; ++i) {
        IShellItem* item = nullptr;
        if (FAILED(psiItemArray->GetItemAt(i, &item)) || !item) {
            return {};
        }
        PWSTR rawPath = nullptr;
        const HRESULT hr = item->GetDisplayName(SIGDN_FILESYSPATH, &rawPath);
        item->Release();
        if (FAILED(hr) || !rawPath) {
            if (rawPath) {
                CoTaskMemFree(rawPath);
            }
            return {};
        }
        paths.emplace_back(rawPath);
        CoTaskMemFree(rawPath);
    }
    return paths;
}

} // namespace

// --- CompareSubCommand ---

CompareSubCommand::CompareSubCommand(MenuEntry entry)
    : entry_(std::move(entry))
{
    dllAddRef();
}

CompareSubCommand::~CompareSubCommand()
{
    dllRelease();
}

IFACEMETHODIMP CompareSubCommand::QueryInterface(REFIID riid, void** ppv)
{
    if (!ppv) {
        return E_POINTER;
    }
    *ppv = nullptr;
    if (riid == IID_IUnknown || riid == IID_IExplorerCommand) {
        *ppv = static_cast<IExplorerCommand*>(this);
        AddRef();
        return S_OK;
    }
    return E_NOINTERFACE;
}

IFACEMETHODIMP_(ULONG) CompareSubCommand::AddRef()
{
    return ++refCount_;
}

IFACEMETHODIMP_(ULONG) CompareSubCommand::Release()
{
    const ULONG count = --refCount_;
    if (count == 0) {
        std::unique_ptr<CompareSubCommand>(this).reset();
    }
    return count;
}

IFACEMETHODIMP CompareSubCommand::GetTitle(IShellItemArray*, LPWSTR* ppszName)
{
    if (!ppszName) {
        return E_POINTER;
    }
    *ppszName = nullptr;
    return SHStrDupW(entry_.title.c_str(), ppszName);
}

IFACEMETHODIMP CompareSubCommand::GetIcon(IShellItemArray*, LPWSTR* ppszIcon)
{
    return copyIconLocation(ppszIcon);
}

IFACEMETHODIMP CompareSubCommand::GetToolTip(IShellItemArray*, LPWSTR* ppszInfotip)
{
    if (ppszInfotip) {
        *ppszInfotip = nullptr;
    }
    return E_NOTIMPL;
}

IFACEMETHODIMP CompareSubCommand::GetCanonicalName(GUID* pguidCommandName)
{
    if (!pguidCommandName) {
        return E_POINTER;
    }
    *pguidCommandName = entry_.canonicalGuid;
    return S_OK;
}

IFACEMETHODIMP CompareSubCommand::GetState(IShellItemArray*, BOOL, EXPCMDSTATE* pCmdState)
{
    if (!pCmdState) {
        return E_POINTER;
    }
    *pCmdState = entry_.enabled ? ECS_ENABLED : ECS_DISABLED;
    return S_OK;
}

IFACEMETHODIMP CompareSubCommand::Invoke(IShellItemArray* psiItemArray, IBindCtx*)
{
    switch (entry_.action) {
    case ActionKind::SelectLeft: {
        std::wstring target = entry_.selectPath;
        const auto freshPaths = extractPathsFromArray(psiItemArray);
        if (!freshPaths.empty()) {
            target = freshPaths[0];
        }
        if (!writeSelectedLeftPath(target)) {
            return E_FAIL;
        }
        showSelectLeftNotificationAsync(target);
        return S_OK;
    }
    case ActionKind::ClearLeft:
        return clearSelectedLeftPath() ? S_OK : E_FAIL;
    case ActionKind::CompareToLeft:
    case ActionKind::CompareSelectedTwo:
    case ActionKind::MergeSelectedThree: {
        const std::wstring exePath = resolveCompareExecutablePath(dllModuleHandle());
        return launchCompareProcess(exePath, entry_.launchArgs) ? S_OK : E_FAIL;
    }
    }
    return E_UNEXPECTED;
}

IFACEMETHODIMP CompareSubCommand::GetFlags(EXPCMDFLAGS* pFlags)
{
    if (!pFlags) {
        return E_POINTER;
    }
    *pFlags = ECF_DEFAULT;
    return S_OK;
}

IFACEMETHODIMP CompareSubCommand::EnumSubCommands(IEnumExplorerCommand** ppEnum)
{
    if (ppEnum) {
        *ppEnum = nullptr;
    }
    return E_NOTIMPL;
}

// --- CompareEnumCommands ---

CompareEnumCommands::CompareEnumCommands(std::vector<MenuEntry> entries)
    : entries_(std::move(entries))
{
    dllAddRef();
}

CompareEnumCommands::~CompareEnumCommands()
{
    dllRelease();
}

IFACEMETHODIMP CompareEnumCommands::QueryInterface(REFIID riid, void** ppv)
{
    if (!ppv) {
        return E_POINTER;
    }
    *ppv = nullptr;
    if (riid == IID_IUnknown || riid == IID_IEnumExplorerCommand) {
        *ppv = static_cast<IEnumExplorerCommand*>(this);
        AddRef();
        return S_OK;
    }
    return E_NOINTERFACE;
}

IFACEMETHODIMP_(ULONG) CompareEnumCommands::AddRef()
{
    return ++refCount_;
}

IFACEMETHODIMP_(ULONG) CompareEnumCommands::Release()
{
    const ULONG count = --refCount_;
    if (count == 0) {
        std::unique_ptr<CompareEnumCommands>(this).reset();
    }
    return count;
}

IFACEMETHODIMP CompareEnumCommands::Next(ULONG celt,
                                         IExplorerCommand** pUICommand,
                                         ULONG* pceltFetched)
{
    if (!pUICommand) {
        return E_POINTER;
    }
    ULONG fetched = 0;
    while (fetched < celt && cursor_ < entries_.size()) {
        pUICommand[fetched] = new CompareSubCommand(entries_[cursor_]);
        ++cursor_;
        ++fetched;
    }
    if (pceltFetched) {
        *pceltFetched = fetched;
    }
    return (fetched == celt) ? S_OK : S_FALSE;
}

IFACEMETHODIMP CompareEnumCommands::Skip(ULONG celt)
{
    const std::size_t remaining = (cursor_ < entries_.size()) ? (entries_.size() - cursor_) : 0;
    const std::size_t step = (celt < remaining) ? celt : remaining;
    cursor_ += step;
    return (step == celt) ? S_OK : S_FALSE;
}

IFACEMETHODIMP CompareEnumCommands::Reset()
{
    cursor_ = 0;
    return S_OK;
}

IFACEMETHODIMP CompareEnumCommands::Clone(IEnumExplorerCommand** ppenum)
{
    if (!ppenum) {
        return E_POINTER;
    }
    auto* clone = new CompareEnumCommands(entries_);
    clone->cursor_ = cursor_;
    *ppenum = clone;
    return S_OK;
}

// --- CompareRootCommand ---

CompareRootCommand::CompareRootCommand()
{
    dllAddRef();
}

CompareRootCommand::~CompareRootCommand()
{
    if (site_) {
        site_->Release();
        site_ = nullptr;
    }
    dllRelease();
}

IFACEMETHODIMP CompareRootCommand::QueryInterface(REFIID riid, void** ppv)
{
    if (!ppv) {
        return E_POINTER;
    }
    *ppv = nullptr;
    if (riid == IID_IUnknown || riid == IID_IExplorerCommand) {
        *ppv = static_cast<IExplorerCommand*>(this);
        AddRef();
        return S_OK;
    }
    if (riid == IID_IObjectWithSite) {
        *ppv = static_cast<IObjectWithSite*>(this);
        AddRef();
        return S_OK;
    }
    return E_NOINTERFACE;
}

IFACEMETHODIMP_(ULONG) CompareRootCommand::AddRef()
{
    return ++refCount_;
}

IFACEMETHODIMP_(ULONG) CompareRootCommand::Release()
{
    const ULONG count = --refCount_;
    if (count == 0) {
        std::unique_ptr<CompareRootCommand>(this).reset();
    }
    return count;
}

IFACEMETHODIMP CompareRootCommand::GetTitle(IShellItemArray*, LPWSTR* ppszName)
{
    if (!ppszName) {
        return E_POINTER;
    }
    *ppszName = nullptr;
    return SHStrDupW(shellStrings(readUiLanguage()).rootTitle, ppszName);
}

IFACEMETHODIMP CompareRootCommand::GetIcon(IShellItemArray*, LPWSTR* ppszIcon)
{
    return copyIconLocation(ppszIcon);
}

IFACEMETHODIMP CompareRootCommand::GetToolTip(IShellItemArray*, LPWSTR* ppszInfotip)
{
    if (ppszInfotip) {
        *ppszInfotip = nullptr;
    }
    return E_NOTIMPL;
}

IFACEMETHODIMP CompareRootCommand::GetCanonicalName(GUID* pguidCommandName)
{
    if (!pguidCommandName) {
        return E_POINTER;
    }
    *pguidCommandName = kClsidCompareRootCommand;
    return S_OK;
}

std::wstring CompareRootCommand::tryQueryBackgroundFolder() const
{
    IUnknown* localSite = nullptr;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        localSite = site_;
        if (localSite) {
            localSite->AddRef();
        }
    }
    if (!localSite) {
        return std::wstring();
    }

    std::wstring folderPath;
    IShellBrowser* shellBrowser = nullptr;
    if (SUCCEEDED(IUnknown_QueryService(localSite, SID_STopLevelBrowser, IID_PPV_ARGS(&shellBrowser)))
        && shellBrowser) {
        IShellView* shellView = nullptr;
        if (SUCCEEDED(shellBrowser->QueryActiveShellView(&shellView)) && shellView) {
            IFolderView* folderView = nullptr;
            if (SUCCEEDED(shellView->QueryInterface(IID_PPV_ARGS(&folderView))) && folderView) {
                IPersistFolder2* persistFolder = nullptr;
                if (SUCCEEDED(folderView->GetFolder(IID_PPV_ARGS(&persistFolder))) && persistFolder) {
                    PIDLIST_ABSOLUTE pidl = nullptr;
                    if (SUCCEEDED(persistFolder->GetCurFolder(&pidl)) && pidl) {
                        wchar_t pathBuf[MAX_PATH * 4] = {};
                        if (SHGetPathFromIDListEx(pidl, pathBuf, static_cast<DWORD>(std::size(pathBuf)), GPFIDL_DEFAULT)) {
                            folderPath = pathBuf;
                        }
                        CoTaskMemFree(pidl);
                    }
                    persistFolder->Release();
                }
                folderView->Release();
            }
            shellView->Release();
        }
        shellBrowser->Release();
    }
    localSite->Release();
    return folderPath;
}

SelectionSnapshot CompareRootCommand::captureSelection(IShellItemArray* psiItemArray) const
{
    SelectionSnapshot snapshot;
    snapshot.paths = extractPathsFromArray(psiItemArray);
    if (snapshot.paths.empty() && !psiItemArray) {
        const std::wstring bgFolder = tryQueryBackgroundFolder();
        if (!bgFolder.empty()) {
            snapshot.paths.push_back(bgFolder);
            snapshot.isBackground = true;
        }
    }
    return snapshot;
}

IFACEMETHODIMP CompareRootCommand::GetState(IShellItemArray* psiItemArray,
                                            BOOL,
                                            EXPCMDSTATE* pCmdState)
{
    if (!pCmdState) {
        return E_POINTER;
    }
    const SelectionSnapshot snapshot = captureSelection(psiItemArray);
    const std::wstring savedLeft = readSelectedLeftPath();
    std::vector<MenuEntry> plan = buildMenuPlan(snapshot, savedLeft);
    const bool hasEntries = !plan.empty();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        cachedEntries_ = std::move(plan);
    }
    *pCmdState = hasEntries ? ECS_ENABLED : ECS_HIDDEN;
    return S_OK;
}

IFACEMETHODIMP CompareRootCommand::Invoke(IShellItemArray*, IBindCtx*)
{
    return S_OK;
}

IFACEMETHODIMP CompareRootCommand::GetFlags(EXPCMDFLAGS* pFlags)
{
    if (!pFlags) {
        return E_POINTER;
    }
    *pFlags = ECF_HASSUBCOMMANDS;
    return S_OK;
}

IFACEMETHODIMP CompareRootCommand::EnumSubCommands(IEnumExplorerCommand** ppEnum)
{
    if (!ppEnum) {
        return E_POINTER;
    }
    std::vector<MenuEntry> snapshotEntries;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        snapshotEntries = cachedEntries_;
    }
    if (snapshotEntries.empty()) {
        *ppEnum = nullptr;
        return E_FAIL;
    }
    *ppEnum = new CompareEnumCommands(std::move(snapshotEntries));
    return S_OK;
}

IFACEMETHODIMP CompareRootCommand::SetSite(IUnknown* pUnkSite)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (site_) {
        site_->Release();
        site_ = nullptr;
    }
    site_ = pUnkSite;
    if (site_) {
        site_->AddRef();
    }
    return S_OK;
}

IFACEMETHODIMP CompareRootCommand::GetSite(REFIID riid, void** ppvSite)
{
    if (!ppvSite) {
        return E_POINTER;
    }
    *ppvSite = nullptr;
    std::lock_guard<std::mutex> lock(mutex_);
    if (!site_) {
        return E_FAIL;
    }
    return site_->QueryInterface(riid, ppvSite);
}

// --- CompareClassFactory ---

CompareClassFactory::CompareClassFactory()
{
    dllAddRef();
}

CompareClassFactory::~CompareClassFactory()
{
    dllRelease();
}

IFACEMETHODIMP CompareClassFactory::QueryInterface(REFIID riid, void** ppv)
{
    if (!ppv) {
        return E_POINTER;
    }
    *ppv = nullptr;
    if (riid == IID_IUnknown || riid == IID_IClassFactory) {
        *ppv = static_cast<IClassFactory*>(this);
        AddRef();
        return S_OK;
    }
    return E_NOINTERFACE;
}

IFACEMETHODIMP_(ULONG) CompareClassFactory::AddRef()
{
    return ++refCount_;
}

IFACEMETHODIMP_(ULONG) CompareClassFactory::Release()
{
    const ULONG count = --refCount_;
    if (count == 0) {
        std::unique_ptr<CompareClassFactory>(this).reset();
    }
    return count;
}

IFACEMETHODIMP CompareClassFactory::CreateInstance(IUnknown* pUnkOuter,
                                                   REFIID riid,
                                                   void** ppvObject)
{
    if (!ppvObject) {
        return E_POINTER;
    }
    *ppvObject = nullptr;
    if (pUnkOuter != nullptr) {
        return CLASS_E_NOAGGREGATION;
    }
    auto* command = new CompareRootCommand();
    const HRESULT hr = command->QueryInterface(riid, ppvObject);
    command->Release();
    return hr;
}

IFACEMETHODIMP CompareClassFactory::LockServer(BOOL fLock)
{
    if (fLock) {
        dllAddRef();
    } else {
        dllRelease();
    }
    return S_OK;
}

} // namespace shell_ext
