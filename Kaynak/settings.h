#pragma once
// Included by main.cpp after Board and Panel.
#pragma comment(lib,"advapi32.lib")

constexpr wchar_t SettingsClass[]=L"WinFolderView.Settings";

// Per-user startup entry. No administrator rights are needed.
struct Startup {
    static inline wstring root=L"Software\\Microsoft\\Windows\\CurrentVersion";
    static constexpr wchar_t name[]=L"WinFolderView";
    static constexpr wchar_t previousName[]=L"KlasorPano";
    static wstring runKey() {return root+L"\\Run";}
    // Windows records here when an entry is turned off in Task Manager.
    static wstring approvedKey() {return root+L"\\Explorer\\StartupApproved\\Run";}
    static wstring command() {
        wchar_t exe[32768]{};
        DWORD size=GetModuleFileNameW(nullptr,exe,32768);
        return !size || size>=32768?L"":L"\""+wstring(exe)+L"\"";
    }
    static bool enabled() {
        vector<wchar_t> value(32768);
        DWORD bytes=DWORD(value.size()*sizeof(wchar_t));
        if(RegGetValueW(HKEY_CURRENT_USER,runKey().c_str(),name,RRF_RT_REG_SZ,nullptr,value.data(),&bytes)) return false;
        if(_wcsicmp(value.data(),command().c_str())) return false;
        BYTE state[64]{};
        bytes=sizeof state;
        return RegGetValueW(HKEY_CURRENT_USER,approvedKey().c_str(),name,RRF_RT_REG_BINARY,nullptr,state,&bytes) ||
               !(state[0]&1);
    }
    static bool set(bool on) {
        if(on) {
            wstring value=command();
            if(value.empty() || RegSetKeyValueW(HKEY_CURRENT_USER,runKey().c_str(),name,REG_SZ,value.c_str(),
                DWORD((value.size()+1)*sizeof(wchar_t)))) return false;
            RegDeleteKeyValueW(HKEY_CURRENT_USER,approvedKey().c_str(),name);
            return enabled();
        }
        LSTATUS status=RegDeleteKeyValueW(HKEY_CURRENT_USER,runKey().c_str(),name);
        return !status || status==ERROR_FILE_NOT_FOUND;
    }
    // Carry over the choice made under the program's old name.
    static void importPrevious() {
        if(RegGetValueW(HKEY_CURRENT_USER,runKey().c_str(),previousName,RRF_RT_REG_SZ,nullptr,nullptr,nullptr)) return;
        BYTE state[64]{};
        DWORD bytes=sizeof state;
        bool on=RegGetValueW(HKEY_CURRENT_USER,approvedKey().c_str(),previousName,RRF_RT_REG_BINARY,nullptr,state,&bytes) ||
                !(state[0]&1);
        if(on && !set(true)) return;
        RegDeleteKeyValueW(HKEY_CURRENT_USER,runKey().c_str(),previousName);
        RegDeleteKeyValueW(HKEY_CURRENT_USER,approvedKey().c_str(),previousName);
    }
};

// Settings saved under the old name are copied once; the original stays.
// That version was only in Turkish, so its users keep seeing Turkish.
void importSettings(const wstring& previous,const wstring& ini) {
    if(CopyFileW(previous.c_str(),ini.c_str(),TRUE))
        WritePrivateProfileStringW(L"General",L"Language",L"tr",ini.c_str());
}
wstring savedLanguage(const wstring& ini) {
    wchar_t code[16]{};
    GetPrivateProfileStringW(L"General",L"Language",L"",code,16,ini.c_str());
    return code;
}

struct SettingsWindow {
    enum Control {StartupBox=1001,IconsBox,HoverBox,SnapBox,ListSizeBox,GridSizeBox,MirrorBox,LanguageBox,OpenFolder};
    static constexpr UINT Reopen=WM_APP+1;
    Board* board;
    HWND h{};
    HFONT normal{},heading{};
    int dpi=96;
    explicit SettingsWindow(Board* owner):board(owner) {}
    SettingsWindow(const SettingsWindow&)=delete;
    SettingsWindow& operator=(const SettingsWindow&)=delete;
    ~SettingsWindow() {if(h) DestroyWindow(h);clearFonts();}
    int u(int n) const {return MulDiv(n,dpi,96);}
    void clearFonts() {
        for(HFONT* font:{&normal,&heading}) if(*font) {DeleteObject(*font);*font=nullptr;}
    }
    void show(HWND source) {
        if(!h) {
            WNDCLASSW wc{};
            wc.lpfnWndProc=proc;wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=SettingsClass;
            wc.hIcon=LoadIconW(wc.hInstance,MAKEINTRESOURCEW(AppIcon));
            wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.hbrBackground=GetSysColorBrush(COLOR_WINDOW);
            RegisterClassW(&wc);
            MONITORINFO info{sizeof info};
            GetMonitorInfoW(MonitorFromWindow(source,MONITOR_DEFAULTTOPRIMARY),&info);
            // Create on the target monitor first, so that Windows reports its DPI.
            if(!CreateWindowExW(WS_EX_APPWINDOW|(rightToLeft()?WS_EX_LAYOUTRTL:0),SettingsClass,tr(Text::SettingsTitle),
                WS_POPUP|WS_CAPTION|WS_SYSMENU|WS_CLIPCHILDREN,info.rcWork.left,info.rcWork.top,100,100,
                nullptr,nullptr,GetModuleHandleW(nullptr),this)) return;
            RECT r{0,0,u(440),u(528)};
            AdjustWindowRectExForDpi(&r,DWORD(GetWindowLongPtrW(h,GWL_STYLE)),FALSE,WS_EX_APPWINDOW,dpi);
            int w=r.right-r.left,ht=r.bottom-r.top;
            SetWindowPos(h,nullptr,(info.rcWork.left+info.rcWork.right-w)/2,(info.rcWork.top+info.rcWork.bottom-ht)/2,
                w,ht,SWP_NOZORDER|SWP_NOACTIVATE);
        }
        refresh();
        if(board->hidden) return;
        ShowWindow(h,SW_SHOWNORMAL);
        SetForegroundWindow(h);
        SetFocus(GetDlgItem(h,StartupBox));
    }
    void refresh() {
        CheckDlgButton(h,StartupBox,Startup::enabled());
        CheckDlgButton(h,IconsBox,board->hideIcons);
        CheckDlgButton(h,HoverBox,board->hoverLists);
        CheckDlgButton(h,SnapBox,board->snapping);
        CheckDlgButton(h,ListSizeBox,board->allShowSizes(true));
        CheckDlgButton(h,GridSizeBox,board->allShowSizes(false));
        CheckDlgButton(h,MirrorBox,board->mirror);
        int choice=0;
        for(int i=0;i<LanguageCount;++i) if(board->language==languages[i].code) choice=i+1;
        SendDlgItemMessageW(h,LanguageBox,CB_SETCURSEL,choice,0);
    }
    void build() {
        while(HWND control=GetWindow(h,GW_CHILD)) DestroyWindow(control);
        clearFonts();
        auto make=[this](int size,int weight) {
            return CreateFontW(-u(size),0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
                OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        };
        normal=make(14,400);heading=make(18,600);
        auto add=[this](const wchar_t* type,const wchar_t* value,DWORD style,int x,int y,int w,int ht,int id,HFONT font) {
            HWND control=CreateWindowExW(0,type,value,WS_CHILD|WS_VISIBLE|style,u(x),u(y),u(w),u(ht),
                h,reinterpret_cast<HMENU>(INT_PTR(id)),GetModuleHandleW(nullptr),nullptr);
            SendMessageW(control,WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);
        };
        auto text=[&](const wchar_t* value,int y,int ht,HFONT font) {
            add(L"STATIC",value,SS_NOPREFIX,24,y,392,ht,-1,font);
        };
        auto check=[&](int id,const wchar_t* value,int y) {
            add(L"BUTTON",value,BS_AUTOCHECKBOX|WS_TABSTOP,24,y,392,26,id,normal);
        };
        text(tr(Text::General),18,28,heading);
        check(StartupBox,tr(Text::StartupOption),54);
        check(IconsBox,tr(Text::IconsOption),86);
        check(HoverBox,tr(Text::HoverOption),118);
        check(SnapBox,tr(Text::SnapOption),150);
        check(ListSizeBox,tr(Text::ListSizeOption),182);
        check(GridSizeBox,tr(Text::GridSizeOption),214);
        check(MirrorBox,tr(Text::MirrorOption),246);
        // Keep the English word too, so a wrong choice is easy to undo.
        wstring caption=tr(Text::Language);
        if(caption!=L"Language") caption+=L" / Language";
        add(L"STATIC",caption.c_str(),SS_NOPREFIX|SS_CENTERIMAGE,24,284,170,28,-1,normal);
        add(L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_TABSTOP|WS_VSCROLL,200,284,216,360,LanguageBox,normal);
        SendDlgItemMessageW(h,LanguageBox,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(tr(Text::SystemLanguage)));
        for(const auto& language:languages)
            SendDlgItemMessageW(h,LanguageBox,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(language.name));
        add(L"STATIC",L"",SS_ETCHEDHORZ,24,330,392,2,-1,normal);
        text(tr(Text::About),346,28,heading);
        text(AppName,382,22,normal);
        text(tr(Text::Version,AppVersion).c_str(),406,22,normal);
        text(tr(Text::Description),430,22,normal);
        add(L"BUTTON",tr(Text::OpenSettingsFolder),BS_PUSHBUTTON|WS_TABSTOP,24,476,240,32,OpenFolder,normal);
        add(L"BUTTON",tr(Text::Close),BS_DEFPUSHBUTTON|WS_TABSTOP,316,476,100,32,IDCANCEL,normal);
    }
    void command(int id) {
        bool on=IsDlgButtonChecked(h,id)==BST_CHECKED;
        switch(id) {
        case StartupBox:
            if(!Startup::set(on)) notify(h,Text::StartupFailed,AppName);
            break;
        case IconsBox:
            board->hideIcons=on;
            if(!board->hidden && !board->applyDesktopIcons())
                notify(h,Text::GuardFailed,AppName);
            break;
        case HoverBox:board->hoverLists=on;break;
        case SnapBox:board->snapping=on;break;
        case ListSizeBox:case GridSizeBox:board->showSizes(id==ListSizeBox,on);break;
        case MirrorBox:board->setMirror(on);break;
        case OpenFolder:
            ShellExecuteW(h,L"open",parent(board->ini).c_str(),nullptr,nullptr,SW_SHOWNORMAL);
            return;
        case IDCANCEL:DestroyWindow(h);return;
        default:return;
        }
        board->saveGeneral();
        refresh();
    }
    static LRESULT CALLBACK proc(HWND window,UINT msg,WPARAM wp,LPARAM lp) {
        auto self=reinterpret_cast<SettingsWindow*>(GetWindowLongPtrW(window,GWLP_USERDATA));
        if(msg==WM_NCCREATE) {
            self=static_cast<SettingsWindow*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            self->h=window;
            SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
        }
        if(self) switch(msg) {
        case WM_CREATE:
            self->dpi=GetDpiForWindow(window);self->build();
            return 0;
        case WM_DPICHANGED: {
            self->dpi=HIWORD(wp);self->build();self->refresh();
            RECT r=*reinterpret_cast<RECT*>(lp);
            SetWindowPos(window,nullptr,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_NOZORDER|SWP_NOACTIVATE);
            return 0;
        }
        case WM_CTLCOLORSTATIC:case WM_CTLCOLORBTN:
            SetTextColor(reinterpret_cast<HDC>(wp),GetSysColor(COLOR_WINDOWTEXT));
            SetBkColor(reinterpret_cast<HDC>(wp),GetSysColor(COLOR_WINDOW));
            return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));
        case WM_ACTIVATE:
            // The startup entry can also be changed in Task Manager.
            if(LOWORD(wp)!=WA_INACTIVE) self->refresh();
            break;
        case WM_COMMAND:
            if(LOWORD(wp)==LanguageBox) {
                if(HIWORD(wp)!=CBN_SELCHANGE) return 0;
                int choice=int(SendDlgItemMessageW(window,LanguageBox,CB_GETCURSEL,0,0));
                self->board->setLanguage(choice>0?languages[choice-1].code:L"");
                // The window is recreated, after this control's own message ends.
                PostMessageW(window,Reopen,0,0);
                return 0;
            }
            if(HIWORD(wp)==BN_CLICKED) self->command(LOWORD(wp));
            return 0;
        case Reopen: {
            RECT r{};
            GetWindowRect(window,&r);
            DestroyWindow(window);
            self->show(self->board->widgets.empty()?nullptr:self->board->widgets.front()->h);
            if(self->h) {
                SetWindowPos(self->h,nullptr,r.left,r.top,0,0,SWP_NOSIZE|SWP_NOZORDER);
                SetFocus(GetDlgItem(self->h,LanguageBox));
            }
            return 0;
        }
        case WM_NCDESTROY:
            self->h=nullptr;
            SetWindowLongPtrW(window,GWLP_USERDATA,0);
            break;
        }
        return DefWindowProcW(window,msg,wp,lp);
    }
};

void Board::openSettings(HWND source) {
    if(!settings) settings=std::make_unique<SettingsWindow>(this);
    settings->show(source);
}
void Board::loadGeneral() {
    if(ini.empty()) return;
    auto get=[this](const wchar_t* key) {return GetPrivateProfileIntW(L"General",key,1,ini.c_str())!=0;};
    hideIcons=get(L"HideIcons");hoverLists=get(L"HoverLists");snapping=get(L"Snap");
    listSizes=get(L"ListSizes");
    gridSizes=GetPrivateProfileIntW(L"General",L"GridSizes",0,ini.c_str())!=0;
    mirror=GetPrivateProfileIntW(L"General",L"Mirror",0,ini.c_str())!=0;
    language=savedLanguage(ini);
    selectLanguage(language);
}
void Board::saveGeneral() {
    if(ini.empty()) return;
    auto put=[this](const wchar_t* key,bool value) {
        WritePrivateProfileStringW(L"General",key,value?L"1":L"0",ini.c_str());
    };
    put(L"HideIcons",hideIcons);put(L"HoverLists",hoverLists);put(L"Snap",snapping);
    put(L"ListSizes",listSizes);put(L"GridSizes",gridSizes);put(L"Mirror",mirror);
    WritePrivateProfileStringW(L"General",L"Language",language.c_str(),ini.c_str());
}
// The settings window covers every widget. Each one's menu can still differ.
bool Board::allShowSizes(bool list) const {
    bool found=false;
    for(const auto& widget:widgets) if(widget->folder()) {
        if(!(list?widget->listSizes:widget->gridSizes)) return false;
        found=true;
    }
    return found || (list?listSizes:gridSizes);
}
void Board::showSizes(bool list,bool on) {
    (list?listSizes:gridSizes)=on;
    for(auto& widget:widgets) if(widget->folder()) widget->setSizes(list,on);
}
void Board::setLanguage(const wstring& code) {
    language=code;
    selectLanguage(code);
    saveGeneral();
    for(Panel* widget:all()) widget->paintAgain();
}
