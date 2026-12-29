#include "shell_ext_guids.h"
#include "shell_ext_logic.h"

#include <shlobj.h>
#include <shobjidl.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {

int g_failures = 0;

bool require(bool condition, const char* message)
{
    if (!condition) {
        ++g_failures;
        std::cerr << "FAILED: " << message << std::endl;
    }
    return condition;
}

std::wstring createTempFile(const std::filesystem::path& path, const char* content)
{
    std::ofstream out(path, std::ios::binary);
    out << content;
    return path.wstring();
}

IShellItemArray* createShellItemArray(const std::vector<std::wstring>& paths)
{
    std::vector<PIDLIST_ABSOLUTE> pidls;
    pidls.reserve(paths.size());
    for (const auto& p : paths) {
        PIDLIST_ABSOLUTE pidl = nullptr;
        if (FAILED(SHParseDisplayName(p.c_str(), nullptr, &pidl, 0, nullptr)) || !pidl) {
            for (auto* item : pidls) {
                CoTaskMemFree(item);
            }
            return nullptr;
        }
        pidls.push_back(pidl);
    }
    IShellItemArray* array = nullptr;
    const HRESULT hr = SHCreateShellItemArrayFromIDLists(
        static_cast<UINT>(pidls.size()),
        const_cast<LPCITEMIDLIST*>(reinterpret_cast<PIDLIST_ABSOLUTE*>(pidls.data())),
        &array);
    for (auto* item : pidls) {
        CoTaskMemFree(item);
    }
    return SUCCEEDED(hr) ? array : nullptr;
}

std::vector<std::wstring> collectSubCommandTitles(IExplorerCommand* rootCmd,
                                                  IShellItemArray* selection)
{
    std::vector<std::wstring> titles;
    IEnumExplorerCommand* enumerator = nullptr;
    if (FAILED(rootCmd->EnumSubCommands(&enumerator)) || !enumerator) {
        return titles;
    }
    IExplorerCommand* sub = nullptr;
    ULONG fetched = 0;
    while (enumerator->Next(1, &sub, &fetched) == S_OK && fetched == 1 && sub) {
        LPWSTR title = nullptr;
        if (SUCCEEDED(sub->GetTitle(selection, &title)) && title) {
            titles.emplace_back(title);
            CoTaskMemFree(title);
        }
        sub->Release();
        sub = nullptr;
    }
    enumerator->Release();
    return titles;
}

using DllGetClassObjectFn = HRESULT(STDAPICALLTYPE*)(REFCLSID, REFIID, LPVOID*);
using DllCanUnloadNowFn = HRESULT(STDAPICALLTYPE*)();

} // namespace

int wmain(int argc, wchar_t* argv[])
{
    if (argc < 2) {
        std::cerr << "Usage: test_shellext <path-to-CompareShellExt.dll>" << std::endl;
        return 1;
    }
    const std::wstring dllPath = argv[1];

    const HRESULT coHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    require(SUCCEEDED(coHr), "CoInitializeEx should succeed");

    // Isolate registry state to a unique temporary HKCU key
    GUID runGuid = {};
    CoCreateGuid(&runGuid);
    wchar_t guidBuf[64] = {};
    StringFromGUID2(runGuid, guidBuf, static_cast<int>(std::size(guidBuf)));
    const std::wstring regSubKey =
        std::wstring(L"Software\\LiHao\\Compare\\ShellExtUnitTests\\") + guidBuf;
    SetEnvironmentVariableW(shell_ext::kStateSubKeyOverrideEnv, regSubKey.c_str());
    SetEnvironmentVariableW(L"BFC_FORCE_LANGUAGE", L"zh_CN");

    const auto tempRoot =
        std::filesystem::temp_directory_path() / (std::wstring(L"CompareShellExtTest_") + guidBuf);
    std::filesystem::create_directories(tempRoot);

    const std::wstring fileLeft =
        shell_ext::normalizeLocalPath(createTempFile(tempRoot / L"左侧 配置 文件.txt", "left"));
    const std::wstring fileRight =
        shell_ext::normalizeLocalPath(createTempFile(tempRoot / L"右侧 配置 文件.txt", "right"));
    const std::wstring fileBase =
        shell_ext::normalizeLocalPath(createTempFile(tempRoot / L"基准 配置 文件.txt", "base"));
    const auto dirLeftPath = tempRoot / L"目录 甲";
    const auto dirRightPath = tempRoot / L"目录 乙";
    std::filesystem::create_directories(dirLeftPath);
    std::filesystem::create_directories(dirRightPath);
    const std::wstring dirLeft = dirLeftPath.wstring();
    const std::wstring dirRight = dirRightPath.wstring();

    // 1. Unit tests on pure shell_ext_logic
    {
        require(shell_ext::quoteWindowsArgument(L"D:\\") == L"\"D:\\\\\"",
                "drive root trailing backslash must be escaped for CommandLineToArgvW");
        require(shell_ext::quoteWindowsArgument(L"C:\\a b\\中文.txt") == L"\"C:\\a b\\中文.txt\"",
                "path with spaces must be quoted");
        const std::wstring longName = L"very_long_chinese_document_filename_2026_final_report_v2.xlsx";
        const std::wstring truncated = shell_ext::truncateMiddle(longName, 36);
        require(truncated.size() == 36 && truncated.find(L"...") != std::wstring::npos
                    && truncated.ends_with(L".xlsx"),
                "middle truncation should preserve extension and cap length");

        shell_ext::SelectionSnapshot singleFile{{fileLeft}, false};
        const auto planNoLeft = shell_ext::buildMenuPlan(singleFile, L"");
        require(planNoLeft.size() == 1 && planNoLeft[0].action == shell_ext::ActionKind::SelectLeft,
                "single file without saved left should offer SelectLeft only");

        shell_ext::SelectionSnapshot singleRight{{fileRight}, false};
        const auto planWithLeft = shell_ext::buildMenuPlan(singleRight, fileLeft);
        require(planWithLeft.size() == 3
                    && planWithLeft[0].action == shell_ext::ActionKind::CompareToLeft
                    && planWithLeft[0].title.find(L"左侧 配置 文件.txt") != std::wstring::npos
                    && planWithLeft[0].launchArgs.size() == 2
                    && planWithLeft[2].action == shell_ext::ActionKind::ClearLeft,
                "single file with saved left should show dynamic CompareToLeft title and ClearLeft");

        // Type mismatch (saved left is file, current is directory) must NOT offer CompareToLeft
        shell_ext::SelectionSnapshot singleDir{{dirLeft}, false};
        const auto planMismatch = shell_ext::buildMenuPlan(singleDir, fileLeft);
        require(planMismatch.size() == 2
                    && planMismatch[0].action == shell_ext::ActionKind::SelectLeft,
                "mismatched file/directory should not offer CompareToLeft");

        // Folder background entry
        shell_ext::SelectionSnapshot bgDir{{dirRight}, true};
        const auto planBg = shell_ext::buildMenuPlan(bgDir, dirLeft);
        require(planBg.size() == 3
                    && planBg[0].action == shell_ext::ActionKind::CompareToLeft
                    && planBg[1].title == L"选择当前文件夹为左侧",
                "folder background should offer current folder selection and dynamic compare");

        // 2-item direct compare (eliminates 3-second registry pairing race)
        shell_ext::SelectionSnapshot twoFiles{{fileLeft, fileRight}, false};
        const auto planTwo = shell_ext::buildMenuPlan(twoFiles, L"");
        require(planTwo.size() == 2
                    && planTwo[0].action == shell_ext::ActionKind::CompareSelectedTwo
                    && planTwo[0].launchArgs.size() == 2,
                "two files should offer direct 2-item compare");

        // 3-item 3-way merge (strict left right base order)
        shell_ext::SelectionSnapshot threeFiles{{fileLeft, fileRight, fileBase}, false};
        const auto planThree = shell_ext::buildMenuPlan(threeFiles, L"");
        require(planThree.size() == 2
                    && planThree[0].action == shell_ext::ActionKind::MergeSelectedThree
                    && planThree[0].launchArgs.size() == 3
                    && shell_ext::pathsEqualIgnoreCase(planThree[0].launchArgs[0], fileLeft)
                    && shell_ext::pathsEqualIgnoreCase(planThree[0].launchArgs[1], fileRight)
                    && shell_ext::pathsEqualIgnoreCase(planThree[0].launchArgs[2], fileBase),
                "three files should offer 3-way merge in left-right-base order");

        // Mixed file + directory must be hidden
        shell_ext::SelectionSnapshot mixed{{fileLeft, dirLeft}, false};
        require(shell_ext::buildMenuPlan(mixed, L"").empty(),
                "mixed file and directory selection should produce empty menu");

        // Bilingual ShellStrings table & live registry language switching (zh_CN / en_US / auto)
        const auto& zhStr = shell_ext::shellStrings(L"zh_CN");
        const auto& enStr = shell_ext::shellStrings(L"en_US");
        require(std::wstring(zhStr.rootTitle) == L"Compare 对比大师",
                "zh_CN rootTitle should be Compare 对比大师");
        require(std::wstring(enStr.rootTitle) == L"Compare"
                    && std::wstring(enStr.selectAsLeft) == L"Select Left Side"
                    && std::wstring(enStr.compareTwoFiles) == L"Compare Selected Files"
                    && std::wstring(enStr.mergeThreeFiles).find(L"3-Way Merge") != std::wstring::npos,
                "en_US shellStrings should provide complete English context menu strings");

        const std::wstring langTestKey = regSubKey + L"\\appLangTest";
        HKEY hLangKey = nullptr;
        if (RegCreateKeyExW(HKEY_CURRENT_USER, langTestKey.c_str(), 0, nullptr, 0,
                            KEY_SET_VALUE, nullptr, &hLangKey, nullptr) == ERROR_SUCCESS) {
            const wchar_t enVal[] = L"en_US";
            RegSetValueExW(hLangKey, shell_ext::kLanguageValueName, 0, REG_SZ,
                           reinterpret_cast<const BYTE*>(enVal), sizeof(enVal));
            require(shell_ext::readUiLanguage(langTestKey) == L"en_US",
                    "readUiLanguage should return en_US when registry language=en_US");
            const wchar_t autoVal[] = L"auto";
            RegSetValueExW(hLangKey, shell_ext::kLanguageValueName, 0, REG_SZ,
                           reinterpret_cast<const BYTE*>(autoVal), sizeof(autoVal));
            const std::wstring autoResolved = shell_ext::readUiLanguage(langTestKey);
            require(autoResolved == L"zh_CN" || autoResolved == L"en_US",
                    "readUiLanguage(auto) should resolve to zh_CN or en_US");
            RegCloseKey(hLangKey);
        }
    }

    // 2. Real COM DLL contract test against CompareShellExt.dll
    HMODULE dll = LoadLibraryW(dllPath.c_str());
    require(dll != nullptr, "CompareShellExt.dll should load cleanly without Qt dependencies");
    if (dll) {
        auto getClassObject =
            reinterpret_cast<DllGetClassObjectFn>(GetProcAddress(dll, "DllGetClassObject"));
        auto canUnloadNow =
            reinterpret_cast<DllCanUnloadNowFn>(GetProcAddress(dll, "DllCanUnloadNow"));
        require(getClassObject != nullptr && canUnloadNow != nullptr,
                "DLL must export DllGetClassObject and DllCanUnloadNow");

        if (getClassObject && canUnloadNow) {
            IClassFactory* factory = nullptr;
            require(SUCCEEDED(getClassObject(
                        shell_ext::kClsidCompareRootCommand, IID_PPV_ARGS(&factory)))
                        && factory != nullptr,
                    "DllGetClassObject should return IClassFactory for CompareRootCommand CLSID");

            if (factory) {
                IExplorerCommand* rootCmd = nullptr;
                require(SUCCEEDED(factory->CreateInstance(nullptr, IID_PPV_ARGS(&rootCmd)))
                            && rootCmd != nullptr,
                        "IClassFactory should create IExplorerCommand");
                require(canUnloadNow() == S_FALSE,
                        "DllCanUnloadNow must return S_FALSE while objects are alive");

                if (rootCmd) {
                    IObjectWithSite* withSite = nullptr;
                    require(SUCCEEDED(rootCmd->QueryInterface(IID_PPV_ARGS(&withSite)))
                                && withSite != nullptr,
                            "CompareRootCommand must implement IObjectWithSite");
                    if (withSite) {
                        withSite->Release();
                    }

                    LPWSTR rootTitle = nullptr;
                    require(SUCCEEDED(rootCmd->GetTitle(nullptr, &rootTitle)) && rootTitle
                                && std::wstring(rootTitle) == L"Compare 对比大师",
                            "root command title should be Compare 对比大师");
                    if (rootTitle) {
                        CoTaskMemFree(rootTitle);
                    }

                    LPWSTR rootIcon = nullptr;
                    require(SUCCEEDED(rootCmd->GetIcon(nullptr, &rootIcon)) && rootIcon
                                && std::wstring(rootIcon).ends_with(L"Compare.exe,0"),
                            "root command icon should point to sibling Compare.exe,0");
                    if (rootIcon) {
                        CoTaskMemFree(rootIcon);
                    }

                    EXPCMDFLAGS flags = ECF_DEFAULT;
                    require(SUCCEEDED(rootCmd->GetFlags(&flags))
                                && (flags & ECF_HASSUBCOMMANDS) != 0,
                            "root command must advertise ECF_HASSUBCOMMANDS");

                    // Select fileLeft via real COM subcommand Invoke
                    IShellItemArray* arrLeft = createShellItemArray({fileLeft});
                    require(arrLeft != nullptr, "SHCreateShellItemArrayFromIDLists should succeed for fileLeft");
                    if (arrLeft) {
                        EXPCMDSTATE state = ECS_HIDDEN;
                        require(SUCCEEDED(rootCmd->GetState(arrLeft, TRUE, &state))
                                    && state == ECS_ENABLED,
                                "root command should be enabled for single file");

                        IEnumExplorerCommand* enumerator = nullptr;
                        require(SUCCEEDED(rootCmd->EnumSubCommands(&enumerator)) && enumerator,
                                "EnumSubCommands should return enumerator");
                        if (enumerator) {
                            IExplorerCommand* selectCmd = nullptr;
                            ULONG fetched = 0;
                            require(enumerator->Next(1, &selectCmd, &fetched) == S_OK
                                        && fetched == 1 && selectCmd,
                                    "first subcommand should be SelectLeft");
                            if (selectCmd) {
                                require(SUCCEEDED(selectCmd->Invoke(arrLeft, nullptr)),
                                        "SelectLeft Invoke should persist selectedLeftPath");
                                selectCmd->Release();
                            }
                            enumerator->Release();
                        }
                        arrLeft->Release();
                    }

                    const std::wstring persisted = shell_ext::readSelectedLeftPath(regSubKey);
                    require(shell_ext::pathsEqualIgnoreCase(persisted, fileLeft),
                            "COM Invoke must persist selectedLeftPath into registry");

                    // Now right-click fileRight and verify dynamic title appears
                    IShellItemArray* arrRight = createShellItemArray({fileRight});
                    if (arrRight) {
                        EXPCMDSTATE state = ECS_HIDDEN;
                        require(SUCCEEDED(rootCmd->GetState(arrRight, TRUE, &state))
                                    && state == ECS_ENABLED,
                                "root command should be enabled for second file");
                        const auto titles = collectSubCommandTitles(rootCmd, arrRight);
                        require(titles.size() == 3
                                    && titles[0].find(L"左侧 配置 文件.txt") != std::wstring::npos
                                    && titles[2] == L"清除已选左侧",
                                "COM subcommands should dynamically display saved left filename");

                        // Invoke ClearLeft (3rd subcommand)
                        IEnumExplorerCommand* enumerator = nullptr;
                        if (SUCCEEDED(rootCmd->EnumSubCommands(&enumerator)) && enumerator) {
                            enumerator->Skip(2);
                            IExplorerCommand* clearCmd = nullptr;
                            ULONG fetched = 0;
                            if (enumerator->Next(1, &clearCmd, &fetched) == S_OK && clearCmd) {
                                require(SUCCEEDED(clearCmd->Invoke(arrRight, nullptr)),
                                        "ClearLeft Invoke should succeed");
                                clearCmd->Release();
                            }
                            enumerator->Release();
                        }
                        arrRight->Release();
                    }
                    require(shell_ext::readSelectedLeftPath(regSubKey).empty(),
                            "ClearLeft Invoke should remove selectedLeftPath from registry");

                    // 3-item selection should be enabled and expose 3-way merge
                    IShellItemArray* arrThree = createShellItemArray({fileLeft, fileRight, fileBase});
                    if (arrThree) {
                        EXPCMDSTATE state = ECS_HIDDEN;
                        require(SUCCEEDED(rootCmd->GetState(arrThree, TRUE, &state))
                                    && state == ECS_ENABLED,
                                "root command should be enabled for 3 files");
                        const auto titles = collectSubCommandTitles(rootCmd, arrThree);
                        require(titles.size() == 2
                                    && titles[0].find(L"三方合并") != std::wstring::npos,
                                "3 files should expose 3-way merge subcommand");
                        arrThree->Release();
                    }

                    // Mixed file + directory should be hidden
                    IShellItemArray* arrMixed = createShellItemArray({fileLeft, dirLeft});
                    if (arrMixed) {
                        EXPCMDSTATE state = ECS_ENABLED;
                        require(SUCCEEDED(rootCmd->GetState(arrMixed, TRUE, &state))
                                    && state == ECS_HIDDEN,
                                "mixed file + directory should hide root command");
                        arrMixed->Release();
                    }

                    rootCmd->Release();
                }
                factory->Release();
            }
            require(canUnloadNow() == S_OK,
                    "DllCanUnloadNow must return S_OK after all COM objects are released");
        }
        FreeLibrary(dll);
    }

    // Cleanup temporary registry and directory
    RegDeleteTreeW(HKEY_CURRENT_USER, regSubKey.c_str());
    std::error_code ec;
    std::filesystem::remove_all(tempRoot, ec);
    CoUninitialize();

    if (g_failures == 0) {
        std::cout << "All CompareShellExt COM & logic tests passed." << std::endl;
    }
    return g_failures == 0 ? 0 : 1;
}
