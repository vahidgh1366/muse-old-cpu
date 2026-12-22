#define WIN32_LEAN_AND_MEAN
#define WINVER 0x0A00
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <string>

static std::wstring Known(REFKNOWNFOLDERID id) {
    PWSTR p = nullptr; std::wstring s;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &p))) { s = p; CoTaskMemFree(p); }
    return s;
}
static bool WriteResource(int id, const std::wstring& path) {
    HRSRC r = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA);
    if (!r) return false;
    HGLOBAL h = LoadResource(nullptr, r);
    DWORD size = SizeofResource(nullptr, r);
    void* data = LockResource(h);
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    BOOL ok = WriteFile(f, data, size, &written, nullptr);
    CloseHandle(f);
    return ok && written == size;
}
static bool MakeShortcut(const std::wstring& link, const std::wstring& target,
                         const std::wstring& workdir, const std::wstring& icon) {
    IShellLinkW* sl = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, (void**)&sl)))
        return false;
    sl->SetPath(target.c_str());
    sl->SetWorkingDirectory(workdir.c_str());
    sl->SetIconLocation(icon.c_str(), 0);
    sl->SetDescription(L"Muse");
    IPersistFile* pf = nullptr;
    bool ok = false;
    if (SUCCEEDED(sl->QueryInterface(IID_IPersistFile, (void**)&pf))) {
        ok = SUCCEEDED(pf->Save(link.c_str(), TRUE));
        pf->Release();
    }
    sl->Release();
    return ok;
}
static void SetRegStr(HKEY k, const wchar_t* name, const std::wstring& v) {
    RegSetValueExW(k, name, 0, REG_SZ, (const BYTE*)v.c_str(), (DWORD)((v.size() + 1) * sizeof(wchar_t)));
}

static std::wstring InstallDir() { return Known(FOLDERID_LocalAppData) + L"\\Programs\\Muse"; }

static int DoInstall() {
    std::wstring dir = InstallDir();
    SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr);
    if (!WriteResource(101, dir + L"\\Muse.exe") ||
        !WriteResource(102, dir + L"\\WebView2Loader.dll") ||
        !WriteResource(103, dir + L"\\Muse.ico")) {
        MessageBoxW(nullptr, L"Installation failed: could not write program files.\nClose Muse if it is open and try again.",
                    L"Muse Setup", MB_ICONERROR | MB_OK);
        return 1;
    }
    // Remove the old browser-app launcher files from previous versions.
    DeleteFileW((dir + L"\\Launch-Muse.vbs").c_str());
    DeleteFileW((dir + L"\\Uninstall.ps1").c_str());
    // Copy this installer as the uninstaller.
    wchar_t self[MAX_PATH];
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    CopyFileW(self, (dir + L"\\Uninstall.exe").c_str(), FALSE);

    std::wstring exe = dir + L"\\Muse.exe";
    std::wstring icon = dir + L"\\Muse.ico";
    MakeShortcut(Known(FOLDERID_Desktop) + L"\\Muse.lnk", exe, dir, icon);
    MakeShortcut(Known(FOLDERID_Programs) + L"\\Muse.lnk", exe, dir, icon);

    HKEY k = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\MuseLite",
            0, nullptr, 0, KEY_WRITE, nullptr, &k, nullptr) == ERROR_SUCCESS) {
        SetRegStr(k, L"DisplayName", L"Muse");
        SetRegStr(k, L"DisplayVersion", L"2.0.0");
        SetRegStr(k, L"Publisher", L"Muse (unofficial lightweight build)");
        SetRegStr(k, L"DisplayIcon", icon);
        SetRegStr(k, L"InstallLocation", dir);
        SetRegStr(k, L"UninstallString", L"\"" + dir + L"\\Uninstall.exe\" /uninstall");
        DWORD one = 1;
        RegSetValueExW(k, L"NoModify", 0, REG_DWORD, (BYTE*)&one, sizeof(one));
        RegSetValueExW(k, L"NoRepair", 0, REG_DWORD, (BYTE*)&one, sizeof(one));
        RegCloseKey(k);
    }
    int r = MessageBoxW(nullptr,
        L"Muse has been installed.\n\nThe Muse icon is on your Desktop and in the Start menu.\nOpen Muse now?",
        L"Muse Setup", MB_ICONINFORMATION | MB_YESNO);
    if (r == IDYES) ShellExecuteW(nullptr, L"open", exe.c_str(), nullptr, dir.c_str(), SW_SHOWNORMAL);
    return 0;
}

static int DoUninstall() {
    int r = MessageBoxW(nullptr, L"Remove Muse from this computer?",
                        L"Muse Uninstall", MB_ICONQUESTION | MB_YESNO);
    if (r != IDYES) return 0;
    std::wstring dir = InstallDir();
    DeleteFileW((Known(FOLDERID_Desktop) + L"\\Muse.lnk").c_str());
    DeleteFileW((Known(FOLDERID_Programs) + L"\\Muse.lnk").c_str());
    RegDeleteKeyW(HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\MuseLite");
    DeleteFileW((dir + L"\\Muse.exe").c_str());
    DeleteFileW((dir + L"\\WebView2Loader.dll").c_str());
    DeleteFileW((dir + L"\\Muse.ico").c_str());
    DeleteFileW((dir + L"\\Launch-Muse.vbs").c_str());
    DeleteFileW((dir + L"\\Uninstall.ps1").c_str());
    // Self-delete the uninstaller and its folder after exit.
    std::wstring cmd = L"/C ping 127.0.0.1 -n 3 >NUL & del /Q \"" + dir +
                       L"\\Uninstall.exe\" & rmdir \"" + dir + L"\"";
    ShellExecuteW(nullptr, L"open", L"cmd.exe", cmd.c_str(), nullptr, SW_HIDE);
    MessageBoxW(nullptr, L"Muse has been removed.", L"Muse Uninstall", MB_ICONINFORMATION | MB_OK);
    return 0;
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR cmdline, int) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    std::wstring args = cmdline ? cmdline : L"";
    int rc;
    if (args.find(L"/uninstall") != std::wstring::npos) {
        rc = DoUninstall();
    } else {
        int r = MessageBoxW(nullptr,
            L"Install Muse on this computer?\n\n"
            L"- Independent Windows program with its own window (not a browser)\n"
            L"- Icon on the Desktop and in the Start menu\n"
            L"- Follows Windows Proxy Settings\n"
            L"- Uninstall from Windows Settings > Apps",
            L"Muse Setup", MB_ICONQUESTION | MB_YESNO);
        rc = (r == IDYES) ? DoInstall() : 0;
    }
    CoUninitialize();
    return rc;
}
