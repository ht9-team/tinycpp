#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define NOMINMAX
#include <windows.h>
#include <commdlg.h>
#include <shlobj.h>
#include <memory>
#include <thread>
#include <vector>
#include "http.h"
#include "libtcpp.h"

enum { ThemeBox = 100, Open, Build, Save, Import, Export, UndoConfig, Pull, Push, Reset, Code, Url, User, Password };
constexpr UINT Finished = WM_APP + 1;
struct Result {
    std::wstring message;
    std::vector<unsigned char> bytes;
    bool refresh = false;
    bool error = false;
};
static HWND window, status, title, subtitle, label, hint;
static HFONT normal, heading, mono;
static HBRUSH background, paper;
static Settings settings{};
static SettingsStore store;
static std::vector<unsigned char> object;
static bool busy, error;
static std::thread task;
static int scale = 96;
static int px(int n) { return MulDiv(n, scale, 96); }
static HWND item(int id) { return GetDlgItem(window, id); }
static COLORREF rgb(int c) { return RGB(c >> 16, (c >> 8) & 255, c & 255); }
static bool system_dark;
static const Theme &theme() {
    return themes[settings.theme == 0 && system_dark ? 2 : settings.theme];
}
static std::wstring text(HWND h) {
    std::wstring s(GetWindowTextLengthW(h) + 1, 0);
    s.resize(GetWindowTextW(h, s.data(), (int)s.size()));
    return s;
}
static void message(const std::wstring &s, bool failed = false) {
    error = failed;
    SetWindowTextW(status, s.c_str());
    InvalidateRect(status, nullptr, TRUE);
}
static void invalidate_object() {
    object.clear();
    EnableWindow(item(Save), FALSE);
}
static void replace_source(const wchar_t *source) {
    // Multi-line EDIT does not send EN_CHANGE on WM_SETTEXT.
    invalidate_object();
    SetWindowTextW(item(Code), source);
}
static void apply_theme() {
    if (!settings.theme) {
        DWORD light = 1, size = sizeof(light);
        system_dark = RegGetValueW(HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
            L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &size) == ERROR_SUCCESS && !light;
    }
    if (background) DeleteObject(background);
    if (paper) DeleteObject(paper);
    background = CreateSolidBrush(rgb(theme().background));
    paper = CreateSolidBrush(rgb(theme().surface));
    SendMessageW(item(ThemeBox), CB_SETCURSEL, settings.theme, 0);
    RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}
static HWND control(const wchar_t *cls, const wchar_t *caption, DWORD style, int id, HFONT font) {
    HWND h = CreateWindowExW(0, cls, caption, WS_CHILD | WS_VISIBLE | style, 0, 0, 1, 1,
                             window, (HMENU)(INT_PTR)id, nullptr, nullptr);
    SendMessageW(h, WM_SETFONT, (WPARAM)font, FALSE);
    return h;
}
static void place(HWND h, int x, int y, int w, int height) {
    MoveWindow(h, px(x), px(y), px(w), px(height), TRUE);
}
static void layout() {
    RECT r{};
    GetClientRect(window, &r);
    int w = MulDiv(r.right, 96, scale), h = MulDiv(r.bottom, 96, scale);
    place(title, 24, 18, 260, 36);
    place(subtitle, 26, 59, 410, 24);
    place(item(ThemeBox), w-230, 26, 150, 400);
    place(item(Reset), w-72, 24, 48, 30);
    place(item(Open), 24, 95, 110, 34);
    place(item(Build), 142, 95, 126, 34);
    place(item(Save), 276, 95, 114, 34);
    place(item(Import), w-308, 95, 88, 34);
    place(item(Export), w-212, 95, 88, 34);
    place(item(UndoConfig), w-116, 95, 92, 34);
    place(item(Code), 24, 143, w-48, h-329);
    place(status, 26, h-174, w-52, 27);
    place(label, 24, h-136, 135, 23);
    place(hint, 160, h-136, w-184, 23);
    place(item(Url), 24, h-106, w-48, 30);
    place(item(User), 24, h-62, (w-254)/2, 32);
    place(item(Password), 32+(w-254)/2, h-62, (w-254)/2, 32);
    place(item(Pull), w-206, h-62, 87, 32);
    place(item(Push), w-111, h-62, 87, 32);
}
static Path choose(bool save, const wchar_t *filter, const wchar_t *ext) {
    wchar_t path[4096]{};
    OPENFILENAMEW o{};
    o.lStructSize = sizeof(o);
    o.hwndOwner = window;
    o.lpstrFile = path;
    o.nMaxFile = 4096;
    o.lpstrFilter = filter;
    o.lpstrDefExt = ext;
    o.Flags = OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    return (save ? GetSaveFileNameW(&o) : GetOpenFileNameW(&o)) ? path : L"";
}
static Result compile(const std::string &src) {
    Result out;
    TCPPResult r{};
    if (tcpp_compile_buffer(src.data(), src.size(), nullptr, 0, &r) != TCPP_BUFFER_TOO_SMALL) {
        out.message = L"Line " + std::to_wstring(r.line) + L", column " + std::to_wstring(r.column) +
                      L"   " + utf16(r.message ? r.message : "Cannot compile");
        out.error = true;
        return out;
    }
    out.bytes.resize(r.size);
    if (tcpp_compile_buffer(src.data(), src.size(), out.bytes.data(), out.bytes.size(), &r) != TCPP_OK) {
        out.bytes.clear();
        out.error = true;
        out.message = L"Compilation failed";
    } else {
        out.message = L"Compiled    /    ELF64    /    " + std::to_wstring(r.size) + L" bytes";
    }
    return out;
}
static void lock_ui(bool active) {
    busy = active;
    for (int id = ThemeBox; id <= Password; ++id)
        EnableWindow(item(id), !active && (id != Save || !object.empty()));
}
static void action(int id) {
    if (busy) return;
    const wchar_t *json = L"JSON settings\0*.json\0\0";
    if (id == ThemeBox || id == Reset) {
        Settings next = settings;
        next.theme = id == Reset ? 0 : (int)SendMessageW(item(ThemeBox), CB_GETCURSEL, 0, 0);
        if (store.save(next)) settings = next;
        else message(L"Could not save theme", true);
        apply_theme();
    } else if (id == Open) {
        Path path = choose(false, L"C++ source\0*.cpp;*.cc;*.cxx\0All files\0*.*\0\0", L"cpp");
        if (path.empty()) return;
        FILE *f = _wfopen(path.c_str(), L"rb");
        if (!f) return message(L"Cannot read source file", true);
        std::string bytes(1024*1024+1, 0);
        bytes.resize(fread(bytes.data(), 1, bytes.size(), f));
        bool ok = !ferror(f) && bytes.size() <= 1024*1024;
        fclose(f);
        std::wstring src = utf16(bytes);
        if (!ok || (src.empty() && !bytes.empty()) || src.find(L'\0') != Path::npos)
            return message(L"Expected UTF-8 source up to 1 MiB", true);
        replace_source(src.c_str());
        message(L"Source opened");
    } else if (id == Save && !object.empty()) {
        Path path = choose(true, L"ELF object\0*.o\0\0", L"o");
        if (path.empty()) return;
        FILE *f = _wfopen(path.c_str(), L"wb");
        bool ok = f && fwrite(object.data(), 1, object.size(), f) == object.size();
        if (f && fclose(f)) ok = false;
        message(ok ? L"Object saved" : L"Write failed", !ok);
    } else if (id == Import || id == Export || id == UndoConfig) {
        Path path = id == UndoConfig ? L"" : choose(id == Export, json, L"json");
        if (id != UndoConfig && path.empty()) return;
        bool ok = id == UndoConfig ? store.rollback() : id == Import ? store.import_file(path)
                                                                 : replace_file(path, settings_json(settings));
        if (ok && store.load(settings)) apply_theme();
        message(ok ? L"Settings updated" : L"Settings operation failed", !ok);
    } else if (id == Build || id == Push || id == Pull) {
        std::string src = id == Build ? utf8(text(item(Code))) : "";
        WindowsDav dav;
        if (id != Build) dav = {text(item(Url)), text(item(User)), text(item(Password))};
        message(id == Build ? L"Compiling…" : L"Synchronizing…");
        lock_ui(true);
        task = std::thread([id, src, dav]() {
            auto result = std::make_unique<Result>();
            if (id == Build) *result = compile(src);
            else {
                SyncResult r = sync_settings(store, utf8(dav.url), id == Push, dav);
                result->refresh = r == SyncResult::ok;
                result->error = !result->refresh;
                result->message = result->refresh ? L"Settings synchronized" :
                    r == SyncResult::conflict ? L"Conflict. Local settings kept, check .remote" :
                    L"Sync failed. Check HTTPS, credentials and server ETag support";
            }
            PostMessageW(window, Finished, id, (LPARAM)result.release());
        });
    }
}
static LRESULT CALLBACK dispatch(HWND h, UINT msg, WPARAM w, LPARAM l) {
    switch (msg) {
    case WM_GETMINMAXINFO: {
        auto limits = (MINMAXINFO *)l;
        limits->ptMinTrackSize = {px(770), px(580)};
        return 0;
    }
    case WM_SETTINGCHANGE:
        if (title && !settings.theme) apply_theme();
        break;
    case WM_SIZE:
        if (title) layout();
        return 0;
    case WM_ERASEBKGND: {
        RECT r{};
        GetClientRect(h, &r);
        if (background) FillRect((HDC)w, &r, background);
        return 1;
    }
    case WM_CTLCOLOREDIT: case WM_CTLCOLORLISTBOX: case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)w;
        bool flat = msg == WM_CTLCOLORSTATIC && (HWND)l != item(Code);
        int ink = (HWND)l == status && error ? theme().error :
                  (HWND)l == title || (HWND)l == label ? theme().accent : theme().foreground;
        SetTextColor(dc, rgb(ink));
        SetBkColor(dc, rgb(flat ? theme().background : theme().surface));
        return (LRESULT)(flat ? background : paper);
    }
    case WM_DRAWITEM: {
        auto d = (DRAWITEMSTRUCT *)l;
        if (d->CtlType != ODT_BUTTON) break;
        bool primary = d->CtlID == Build;
        int color = primary ? theme().accent : theme().surface;
        if (d->itemState & ODS_SELECTED) color = theme().border;
        SetDCBrushColor(d->hDC, rgb(color));
        FillRect(d->hDC, &d->rcItem, (HBRUSH)GetStockObject(DC_BRUSH));
        SetBkMode(d->hDC, TRANSPARENT);
        int ink = primary ? theme().background : theme().foreground;
        SetTextColor(d->hDC, rgb(d->itemState & ODS_DISABLED ? theme().border : ink));
        auto titleText = text(d->hwndItem);
        DrawTextW(d->hDC, titleText.c_str(), -1, &d->rcItem, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        if (d->itemState & ODS_FOCUS) DrawFocusRect(d->hDC, &d->rcItem);
        return TRUE;
    }
    case WM_COMMAND:
        if (LOWORD(w) == Code && HIWORD(w) == EN_CHANGE) {
            invalidate_object();
            if (status) message(L"Edited    /    Compile to update the object");
        } else if ((LOWORD(w) == ThemeBox && HIWORD(w) == CBN_SELCHANGE) ||
                   (LOWORD(w) >= Open && LOWORD(w) <= Reset && HIWORD(w) == BN_CLICKED))
            action(LOWORD(w));
        return 0;
    case Finished: {
        task.join();
        std::unique_ptr<Result> result((Result *)l);
        if (w == Build) object = std::move(result->bytes);
        if (result->refresh && store.load(settings)) apply_theme();
        lock_ui(false);
        message(result->message, result->error);
        return 0;
    }
    case WM_CLOSE:
        if (busy) { message(L"Please wait for the current operation"); return 0; }
        DestroyWindow(h);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, msg, w, l);
}

static HFONT font(const wchar_t *name, int size, int weight) {
    return CreateFontW(-px(size), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, name);
}
static int exercise() {
    for (int i = 0; i < 16; ++i) {
        SendMessageW(item(ThemeBox), CB_SETCURSEL, i, 0);
        SendMessageW(window, WM_COMMAND, MAKEWPARAM(ThemeBox, CBN_SELCHANGE), 0);
        Settings loaded{};
        SendMessageW(window, WM_SETTINGCHANGE, 0, 0);
        if (!store.load(loaded) || loaded.theme != i ||
            &theme() != &themes[i == 0 && system_dark ? 2 : i]) return 2;
    }
    if (!store.rollback() || !store.load(settings) || settings.theme != 14) return 3;
    if (text(title).find(utf16(tcpp_version())) == Path::npos) return 4;
    SendMessageW(item(Build), BM_CLICK, 0, 0);
    MSG msg{};
    while (busy && GetMessageW(&msg, nullptr, 0, 0) > 0) DispatchMessageW(&msg);
    if (object.size() < 64 || memcmp(object.data(), "\177ELF", 4)) return 5;
    SendMessageW(item(Code), EM_SETSEL, 0, 0);
    SendMessageW(item(Code), EM_REPLACESEL, TRUE, (LPARAM)L" ");
    if (!object.empty() || IsWindowEnabled(item(Save))) return 8;
    SendMessageW(item(Build), BM_CLICK, 0, 0);
    while (busy && GetMessageW(&msg, nullptr, 0, 0) > 0) DispatchMessageW(&msg);
    if (object.empty()) return 9;
    replace_source(L"int main( {");
    if (!object.empty() || IsWindowEnabled(item(Save))) return 6;
    SendMessageW(item(Build), BM_CLICK, 0, 0);
    while (busy && GetMessageW(&msg, nullptr, 0, 0) > 0) DispatchMessageW(&msg);
    return error && object.empty() ? 0 : 7;
}
int WINAPI wWinMain(HINSTANCE app, HINSTANCE, LPWSTR args, int show) {
    SetProcessDPIAware();
    HDC screen = GetDC(nullptr);
    scale = GetDeviceCaps(screen, LOGPIXELSX);
    ReleaseDC(nullptr, screen);
    bool testing = wcscmp(args, L"--self-test") == 0;
    wchar_t home[MAX_PATH]{};
    if (testing) {
        if (!GetTempPathW(MAX_PATH, home)) return 10;
    } else if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, home))) return 10;
    Path dir = Path(home) + (testing ? L"\\TinyCPP-check-" + std::to_wstring(GetCurrentProcessId()) : L"\\TinyCPP");
    CreateDirectoryW(dir.c_str(), nullptr);
    store.path = dir + L"\\settings.json";
    bool loaded = store.load(settings);
    WNDCLASSW wc{};
    wc.lpfnWndProc = dispatch;
    wc.hInstance = app;
    wc.lpszClassName = L"TinyCPPWindow";
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    if (!RegisterClassW(&wc)) return 11;
    std::wstring name = L"TinyCPP   " + utf16(tcpp_version());
    window = CreateWindowW(wc.lpszClassName, name.c_str(), WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                           CW_USEDEFAULT, CW_USEDEFAULT, px(940), px(760), nullptr, nullptr, app, nullptr);
    if (!window) return 12;
    normal = font(L"Segoe UI", 15, FW_NORMAL);
    heading = font(L"Segoe UI", 26, FW_SEMIBOLD);
    mono = font(L"Consolas", 17, FW_NORMAL);
    title = control(L"STATIC", name.c_str(), 0, 0, heading);
    subtitle = control(L"STATIC", L"C++ source     /     Linux x86-64     /     ELF object", 0, 0, normal);
    label = control(L"STATIC", L"WebDAV settings", 0, 0, normal);
    hint = control(L"STATIC", L"HTTPS file URL above username and password. Credentials stay in memory.", 0, 0, normal);
    status = control(L"STATIC", L"Ready", SS_LEFTNOWORDWRAP, 0, normal);
    HWND list = control(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, ThemeBox, normal);
    for (const Theme &t : themes) SendMessageW(list, CB_ADDSTRING, 0, (LPARAM)utf16(t.id).c_str());
    const wchar_t *buttons[] = {L"Open .cpp", L"Compile", L"Save .o", L"Import", L"Export",
                                L"Rollback", L"Pull", L"Push", L"Auto"};
    for (int i = Open; i <= Reset; ++i)
        control(L"BUTTON", buttons[i-Open], BS_OWNERDRAW | WS_TABSTOP, i, normal);
    HWND editor = control(L"EDIT", L"", ES_MULTILINE | ES_AUTOVSCROLL | WS_VSCROLL | WS_HSCROLL |
                            ES_AUTOHSCROLL | ES_WANTRETURN | WS_TABSTOP, Code, mono);
    SendMessageW(editor, EM_SETLIMITTEXT, 1024*1024, 0);
    replace_source(L"int main() {\r\n    return 42;\r\n}\r\n");
    for (int id = Url; id <= Password; ++id) {
        HWND edit = control(L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL | (id == Password ? ES_PASSWORD : 0), id, normal);
        SendMessageW(edit, EM_SETLIMITTEXT, 2048, 0);
        SendMessageW(edit, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(px(8), px(8)));
    }
    layout();
    apply_theme();
    lock_ui(false);
    if (!loaded) message(L"Invalid local configuration. Original file preserved.", true);
    else message(L"Ready    /    Compile a single source file without external headers");
    int code = 0;
    if (testing) {
        code = exercise();
        DestroyWindow(window);
        DeleteFileW(store.path.c_str());
        DeleteFileW((store.path + L".bak").c_str());
        RemoveDirectoryW(dir.c_str());
    } else {
        ShowWindow(window, show);
        SetFocus(editor);
        MSG msg{};
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            if (!IsDialogMessageW(window, &msg)) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }
    }
    if (task.joinable()) task.join();
    DeleteObject(normal);
    DeleteObject(heading);
    DeleteObject(mono);
    DeleteObject(background);
    DeleteObject(paper);
    return code;
}
