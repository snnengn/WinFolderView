// Test harness. Only the explicitly supplied fixture folder is read.
#include "main.cpp"
#include <cstdio>
#include <cassert>

bool waitFor(Panel& panel,int count,DWORD timeout=4500) {
    ULONGLONG end=GetTickCount64()+timeout;
    while(GetTickCount64()<end) {
        MSG msg{};
        while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
            TranslateMessage(&msg);DispatchMessageW(&msg);
        }
        if(!panel.busy && panel.count()==count) return true;
        MsgWaitForMultipleObjects(0,nullptr,FALSE,10,QS_ALLINPUT);
    }
    return false;
}
void render(Panel& p,const wchar_t *file) {
    HDC dc=CreateCompatibleDC(nullptr);
    BITMAPINFO info{};
    auto &b=info.bmiHeader;
    b.biSize=sizeof b;b.biWidth=p.width;b.biHeight=-p.height;b.biPlanes=1;b.biBitCount=32;
    void *data=nullptr;
    HBITMAP bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&data,nullptr,0);
    auto old=SelectObject(dc,bitmap);
    SendMessageW(p.h,WM_PRINTCLIENT,(WPARAM)dc,PRF_CLIENT);
    GdiFlush();
    if(file) {
        FILE *out=nullptr; _wfopen_s(&out,file,L"wb"); assert(out);
        BITMAPFILEHEADER header{};header.bfType=0x4D42;
        header.bfOffBits=sizeof header+sizeof b;
        header.bfSize=header.bfOffBits+4*p.width*p.height;
        fwrite(&header,sizeof header,1,out);fwrite(&b,sizeof b,1,out);
        fwrite(data,4,p.width*p.height,out);fclose(out);
    }
    SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);
}
void savePicture(HWND window,const wchar_t* file) {
    RECT r{};
    GetWindowRect(window,&r);
    const int w=r.right-r.left,ht=r.bottom-r.top;
    BITMAPINFO info{};
    auto& b=info.bmiHeader;
    b.biSize=sizeof b;b.biWidth=w;b.biHeight=-ht;b.biPlanes=1;b.biBitCount=32;
    void* data=nullptr;
    HDC dc=CreateCompatibleDC(nullptr);
    HBITMAP bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&data,nullptr,0);
    auto old=SelectObject(dc,bitmap);
    SendMessageW(window,WM_PRINT,reinterpret_cast<WPARAM>(dc),PRF_CLIENT|PRF_CHILDREN|PRF_ERASEBKGND|PRF_NONCLIENT);
    GdiFlush();
    FILE* out=nullptr;_wfopen_s(&out,file,L"wb");assert(out);
    BITMAPFILEHEADER header{};header.bfType=0x4D42;
    header.bfOffBits=sizeof header+sizeof b;header.bfSize=header.bfOffBits+4*w*ht;
    fwrite(&header,sizeof header,1,out);fwrite(&b,sizeof b,1,out);fwrite(data,4,size_t(w)*ht,out);fclose(out);
    SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);
}
int wmain(int argc,wchar_t** argv) {
    setvbuf(stdout,nullptr,_IONBF,0); // keep messages when an assertion stops the program
    if(argc!=2) {puts("Usage: test.exe <new test directory>"); return 1;}
    const wstring folder=argv[1];
    if(!CreateDirectoryW(folder.c_str(),nullptr)) {puts("Test requires a NEW directory.");return 2;}
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    OleInitialize(nullptr);
    INITCOMMONCONTROLSEX cc{sizeof cc,ICC_STANDARD_CLASSES};InitCommonControlsEx(&cc);
    auto instance=GetModuleHandleW(nullptr);
    WNDCLASSW wc{};wc.lpfnWndProc=Panel::proc;wc.hInstance=instance;wc.lpszClassName=ClassName;
    assert(RegisterClassW(&wc));
    for(int size:{16,32,48,256}) {
        HICON icon=appIcon(size);
        ICONINFO parts{};
        BITMAP image{};
        assert(icon && GetIconInfo(icon,&parts) && GetObjectW(parts.hbmColor,sizeof image,&image) && image.bmWidth==size);
        DeleteObject(parts.hbmColor);DeleteObject(parts.hbmMask);DestroyIcon(icon);
    }
    puts("PASS: app icon");
    {
        SnapAxis beside{708,1108,true,true,324,12};
        beside.align(20,700,16,false);
        assert(beside.offset==8);
        beside.align(712,1200,16,false);
        assert(beside.offset==4);
        LONG left=708,right=1108;
        beside.apply(left,right);
        assert(left==712 && right==1112);
        SnapAxis center{-1163,-763,true,true,324,12};
        center.align(-1920,0,16,true);
        assert(center.offset==3);
        SnapAxis resize{100,503,false,true,324,12};
        resize.align(98,500,16,false);
        assert(resize.offset==-3);
        SnapAxis minimum{100,425,true,false,324,12};
        minimum.align(110,800,16,false);
        assert(minimum.offset==0);
        SnapAxis freeMove{44,444,true,true,324,12};
        freeMove.align(0,1920,16,true);
        assert(freeMove.offset==0);
        SnapAxis pair{741,1141,true,true,324,12};
        assert(pair.space({{16,700}},{0,1920},16,32) && pair.offset==-25);
        SnapAxis middle{472,872,true,true,324,12};
        assert(middle.space({{20,420},{900,1300}},{0,1920},16,32));
        assert(middle.start+middle.offset-420==900-middle.end-middle.offset);
        SnapAxis extend{916,1316,true,true,324,12};
        assert(extend.space({{20,420},{460,860}},{0,1920},16,32));
        assert(extend.start+extend.offset-860==40);
        SnapAxis reverse{-1480,-1080,true,true,324,12};
        assert(reverse.space({{-1060,-660},{-630,-230}},{-1920,0},16,32));
        assert(-1060-reverse.end-reverse.offset==30);
        assert(!freeMove.space({{1040,1500}},{0,1920},16,32));
        puts("PASS: paired widgets, equal gaps, spacing repeated in both directions");
        puts("PASS: snap distance, nearest edge, spacing, center, resize limits");
    }
    vector<wstring> dirs{L"Fotoğraflar",L"Projeler",L"Tasarım"};
    vector<wstring> files{L"Hafta sonu.txt",L"Siparişler.xlsx",L"Renk kartelası.pdf",L"Çizimler.zip",
        L"Notlar.txt",L"WinFolderView kullanım kılavuzu.docx",L"Sunum.pptx",L"Mavi.jpg",L"örnek.png"};
    for(const auto& d:dirs) assert(CreateDirectoryW(join(folder,d).c_str(),nullptr));
    for(const auto& f:files) {
        auto file=CreateFileW(join(folder,f).c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        assert(file!=INVALID_HANDLE_VALUE); CloseHandle(file);
    }
    {
        auto other=CreateWindowExW(WS_EX_TOOLWINDOW,L"STATIC",L"Test",WS_POPUP,
            0,0,320,240,nullptr,nullptr,instance,nullptr);
        assert(other);
        Panel p;p.path=folder;p.temporary=true;
        auto h=CreateWindowExW(WS_EX_TOOLWINDOW,ClassName,AppName,WS_POPUP|WS_THICKFRAME,0,0,
            464,373,nullptr,nullptr,instance,&p);
        assert(h);
        p.position();assert(p.mode==Desktop && !p.compact);
        // Try raising the panel, then compare the two hidden test windows in Z order.
        SetWindowPos(h,HWND_TOP,0,0,0,0,SWP_NOACTIVATE|SWP_NOMOVE|SWP_NOSIZE);
        HWND prev=GetWindow(h,GW_HWNDPREV);
        while(prev && prev!=other) prev=GetWindow(prev,GW_HWNDPREV);
        assert(prev==other);
        // Win+D can put the desktop above the bottom of the window stack.
        // Keep the widget between a regular window and that desktop on focus.
        HWND shell=CreateWindowExW(WS_EX_TOOLWINDOW,L"STATIC",L"Desktop",WS_POPUP,
            0,0,320,240,nullptr,nullptr,instance,nullptr);
        assert(shell);
        SetWindowPos(shell,h,0,0,0,0,SWP_NOACTIVATE|SWP_NOMOVE|SWP_NOSIZE);
        SetWindowPos(h,HWND_TOP,0,0,0,0,SWP_NOACTIVATE|SWP_NOMOVE|SWP_NOSIZE);
        HWND below=GetWindow(h,GW_HWNDNEXT);
        while(below && below!=shell) below=GetWindow(below,GW_HWNDNEXT);
        assert(below==shell);
        DestroyWindow(shell);DestroyWindow(other);
        puts("PASS: desktop Z order");
        assert(waitFor(p,12));assert(!p.model.error && p.model.watching);
        assert(p.model.files[0].name==dirs[0]);
        printf("client %dx%d at %d dpi\n",p.width,p.height,p.dpi);
        render(p,nullptr);waitFor(p,-1,1200);
        // Show a neutral path in the preview instead of a personal profile name.
        p.path=L"C:\\Belgeler\\Çalışmalar";
        for(int i=0;i<ThemeCount;++i) {
            p.execute(ThemeMenu+i);
            assert(p.theme==i);
            render(p,nullptr);
        }
        p.execute(ThemeMenu+Mica);
        assert(p.transparency==ThemeDefault);
        p.execute(BlurOff);
        assert(p.transparency==70 && !p.blur);
        for(int i=0;i<ThemeCount;++i) {
            p.execute(ThemeMenu+i);
            for(int percent:{0,50,100}) {
                p.execute(TransparencyMenu+percent/10);
                assert(p.transparency==percent && !p.blur);
                vector<DWORD> pixels(size_t(p.width)*p.height);
                p.surface.background(pixels.data(),p.width,p.height,p.dpi);
                double sum=0;
                for(DWORD pixel:pixels) sum+=pixel>>24;
                double average=sum/pixels.size();
                if(percent==0) assert(average==255);
                if(percent==50) assert(average>120 && average<165);
                if(percent==100) assert(average<75);
            }
        }
        p.execute(TransparencyMenu+10);
        {
            vector<DWORD> pixels(size_t(p.width)*p.height);
            p.surface.background(pixels.data(),p.width,p.height,p.dpi);
            HDC screen=GetDC(nullptr),dc=CreateCompatibleDC(screen);
            HBITMAP bitmap=CreateCompatibleBitmap(screen,p.width,p.height);
            auto old=SelectObject(dc,bitmap);
            // Put the sample in the middle, away from the theme's rim.
            RECT area{100,150,300,200};
            assert(p.surface.text(dc,p.bold,L"Test",area,RGB(255,255,255),DT_LEFT|DT_VCENTER|DT_SINGLELINE));
            SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);ReleaseDC(nullptr,screen);
            p.surface.composite(pixels.data(),true);
            int solid=0,soft=0;
            for(int y=area.top;y<area.bottom;++y) for(int x=area.left;x<area.right;++x) {
                DWORD pixel=pixels[size_t(y)*p.width+x],alpha=pixel>>24;
                assert((pixel&255)<=alpha && ((pixel>>8)&255)<=alpha && ((pixel>>16)&255)<=alpha);
                if(alpha==255 && (pixel&255)>240) ++solid;
                if(alpha>60 && alpha<230) ++soft;
            }
            assert(solid>10 && soft>50);
        }
        p.execute(ThemeLook);
        assert(p.transparency==ThemeDefault && p.blur);
        p.execute(ThemeMenu+Mica);
        render(p,L"bin\\grid.bmp");
        p.execute(SizeMenu+LastSize);
        assert(p.iconSize()==96 && p.row()==p.u(156));
        RECT largeIcon=p.box(0);
        assert(p.hit({largeIcon.left+1,largeIcon.top+1})==0);
        render(p,nullptr);
        p.execute(SizeMenu+2);
        p.path=folder;
        const auto extra=join(folder,L"Yeni Klasör"),renamed=join(folder,L"Başka");
        assert(CreateDirectoryW(extra.c_str(),nullptr));assert(waitFor(p,13));
        assert(MoveFileW(extra.c_str(),renamed.c_str()));waitFor(p,-1,500);
        assert(p.model.files.front().name==L"Başka");
        assert(RemoveDirectoryW(renamed.c_str()));assert(waitFor(p,12));
        SendMessageW(h,WM_KEYDOWN,VK_HOME,0);SendMessageW(h,WM_KEYDOWN,VK_RETURN,0);
        assert(waitFor(p,0));assert(p.path==join(folder,dirs[0]));
        SendMessageW(h,WM_KEYDOWN,VK_BACK,0);assert(waitFor(p,12));assert(p.path==folder);
        p.execute(List);SendMessageW(h,WM_KEYDOWN,VK_END,0);
        assert(p.sel==11);assert(p.scroll==p.limit());
        render(p,L"bin\\list.bmp");
        p.execute(Grid);p.navigate(extra);
        assert(waitFor(p,0));assert(p.model.error!=0);
        p.execute(Back);assert(waitFor(p,12));
        DestroyWindow(h);
    }
    {
        Board board;
        board.hidden=board.temporary=true;
        board.ini=join(folder,L"test.ini");
        auto ini=CreateFileW(board.ini.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        assert(ini!=INVALID_HANDLE_VALUE);
        WORD bom=0xfeff;DWORD written;
        assert(WriteFile(ini,&bom,sizeof bom,&written,nullptr));CloseHandle(ini);
        auto first=join(folder,dirs[0]),second=join(folder,dirs[1]);
        assert(WritePrivateProfileStringW(L"Panel",L"Path",first.c_str(),board.ini.c_str()));
        assert(board.create(L"",true));
        auto& left=*board.widgets.front();
        assert(left.path==first && waitFor(left,0));
        MONITORINFO monitor{sizeof monitor};
        assert(GetMonitorInfoW(MonitorFromWindow(left.h,MONITOR_DEFAULTTOPRIMARY),&monitor));
        RECT proposed{monitor.rcWork.left+left.u(19),monitor.rcWork.top+left.u(13),0,0};
        proposed.right=proposed.left+left.u(400);
        proposed.bottom=proposed.top+left.u(250);
        left.moveOrigin=proposed;
        OffsetRect(&left.moveOrigin,left.u(60),left.u(60));
        left.snap(proposed,0);
        assert(proposed.left==monitor.rcWork.left+left.u(16));
        assert(proposed.top==monitor.rcWork.top+left.u(16));
        assert(proposed.right-proposed.left==left.u(400));
        assert(proposed.bottom-proposed.top==left.u(250));
        RECT vertical=proposed;
        OffsetRect(&vertical,left.u(3),left.u(2));
        left.moveOrigin=vertical;
        OffsetRect(&left.moveOrigin,0,left.u(90));
        RECT inFlight=vertical;
        SendMessageW(left.h,WM_MOVING,0,reinterpret_cast<LPARAM>(&inFlight));
        assert(EqualRect(&inFlight,&vertical));
        left.snap(vertical,0);
        assert(vertical.left==left.moveOrigin.left && vertical.top==proposed.top);
        left.moveOrigin=vertical;
        OffsetRect(&vertical,0,left.u(3));
        left.snap(vertical,0);
        assert(vertical.top==proposed.top+left.u(3));
        left.moving=false;
        puts("PASS: free vertical drag, drop alignment, fine positioning");
        RECT heading=left.titleBox();
        assert(heading.right>heading.left && left.control({heading.right-2,heading.top+2})==-1);
        assert(left.heading()==dirs[0]);
        auto rename=[&](const wchar_t* name,WPARAM key) {
            left.execute(Rename);
            HWND edit=left.titleEdit;
            assert(edit);
            SetWindowTextW(edit,name);
            SendMessageW(edit,WM_KEYDOWN,key,0);
            waitFor(left,-1,50);
            assert(!left.titleEdit && !IsWindow(edit));
        };
        {
            RECT box=left.titleBox(),origin{};
            GetWindowRect(left.h,&origin);
            POINT inside{box.left+left.u(5),(box.top+box.bottom)/2},outside{box.right-left.u(3),inside.y};
            assert(left.onTitle(inside) && !left.onTitle(outside));
            auto hitTest=[&](POINT p) {
                return SendMessageW(left.h,WM_NCHITTEST,0,MAKELPARAM(origin.left+p.x,origin.top+p.y));
            };
            assert(hitTest(inside)==HTCLIENT && hitTest(outside)==HTCAPTION);
            SendMessageW(left.h,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(inside.x,inside.y));
            assert(left.titlePress && !left.titleEdit);
            SendMessageW(left.h,WM_LBUTTONUP,0,MAKELPARAM(inside.x,inside.y));
            assert(!left.titlePress && left.titleEdit);
            SendMessageW(left.titleEdit,WM_KEYDOWN,VK_ESCAPE,0);
            waitFor(left,-1,50);
            // Dragging the words must not start editing. Pinning avoids a modal move here.
            left.locks=Panel::LockMove;
            SendMessageW(left.h,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(inside.x,inside.y));
            SendMessageW(left.h,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(inside.x+30,inside.y));
            SendMessageW(left.h,WM_LBUTTONUP,0,MAKELPARAM(inside.x+30,inside.y));
            assert(!left.titlePress && !left.titleEdit);
            left.locks=0;
            puts("PASS: click title to rename, drag title without renaming");
        }
        {
            // Use a private registry key, never the user's real startup list.
            const wstring key=L"Software\\WinFolderView.Test."+std::to_wstring(GetCurrentProcessId());
            Startup::root=key;
            assert(!Startup::enabled());
            left.execute(Settings);
            auto& window=*board.settings;
            assert(window.h);
            auto toggle=[&](int id) {SendMessageW(GetDlgItem(window.h,id),BM_CLICK,0,0);};
            toggle(SettingsWindow::StartupBox);
            assert(Startup::enabled() && IsDlgButtonChecked(window.h,SettingsWindow::StartupBox));
            BYTE off[12]{3};
            assert(!RegSetKeyValueW(HKEY_CURRENT_USER,Startup::approvedKey().c_str(),Startup::name,REG_BINARY,off,sizeof off));
            assert(!Startup::enabled());
            assert(Startup::set(true) && Startup::enabled());
            assert(Startup::set(false) && !Startup::enabled() && Startup::set(false));
            // The entry of the old program name moves over, unless it was turned off.
            for(bool disabled:{false,true}) {
                assert(!RegSetKeyValueW(HKEY_CURRENT_USER,Startup::runKey().c_str(),Startup::previousName,REG_SZ,L"x",4));
                if(disabled) assert(!RegSetKeyValueW(HKEY_CURRENT_USER,Startup::approvedKey().c_str(),
                    Startup::previousName,REG_BINARY,off,sizeof off));
                Startup::importPrevious();
                assert(Startup::enabled()==!disabled);
                assert(RegGetValueW(HKEY_CURRENT_USER,Startup::runKey().c_str(),Startup::previousName,
                    RRF_RT_REG_SZ,nullptr,nullptr,nullptr)==ERROR_FILE_NOT_FOUND);
                assert(Startup::set(false));
            }
            assert(!RegDeleteTreeW(HKEY_CURRENT_USER,key.c_str()));
            {
                const auto copy=join(folder,L"copy.ini");
                board.saveLayout();
                importSettings(board.ini,copy);
                assert(savedLanguage(copy)==L"tr" && savedLanguage(board.ini).empty());
                assert(GetPrivateProfileIntW(L"Board",L"Count",0,copy.c_str())==1);
                assert(WritePrivateProfileStringW(L"General",L"Language",L"fr",copy.c_str()));
                importSettings(board.ini,copy);
                assert(savedLanguage(copy)==L"fr");
                assert(DeleteFileW(copy.c_str()));
                puts("PASS: settings and startup entry carried over from the old name");
            }
            // Every language must have every text, and it must fit its place.
            HDC dc=GetDC(nullptr);
            auto measure=[&](HFONT font,const wchar_t* value) {
                auto old=SelectObject(dc,font);
                SIZE size{};
                GetTextExtentPoint32W(dc,value,int(wcslen(value)),&size);
                SelectObject(dc,old);
                return int(size.cx);
            };
            bool fits=true;
            for(int i=0;i<LanguageCount;++i) {
                for(auto& row:translations) assert(row[i] && *row[i]);
                SendDlgItemMessageW(window.h,SettingsWindow::LanguageBox,CB_SETCURSEL,i+1,0);
                SendMessageW(window.h,WM_COMMAND,MAKEWPARAM(SettingsWindow::LanguageBox,CBN_SELCHANGE),0);
                waitFor(left,-1,30);
                assert(window.h && currentLanguage==i && savedLanguage(board.ini)==languages[i].code);
                auto check=[&](HFONT font,Text text,int limit) {
                    int size=measure(font,tr(text));
                    if(size<=limit) return;
                    printf("TOO WIDE: %ls, text %d: %d > %d\n",languages[i].code,int(text),size,limit);
                    fits=false;
                };
                for(Text text:{Text::StartupOption,Text::IconsOption,Text::HoverOption,Text::SnapOption,Text::ListSizeOption,Text::GridSizeOption,Text::MirrorOption})
                    check(window.normal,text,window.u(368));
                check(window.normal,Text::Description,window.u(392));
                check(window.normal,Text::OpenSettingsFolder,window.u(224));
                check(window.normal,Text::Close,window.u(88));
                for(Text text:{Text::StatusDesktop,Text::StatusTop,Text::StatusWindow}) check(left.miniSize,text,left.u(79));
                for(Text text:{Text::RetryHint,Text::EmptyHint}) check(left.normal,text,left.u(MinWidth));
                // The sorted column also holds an arrow.
                for(Text text:{Text::SortDate,Text::SortSize}) check(left.miniSize,text,left.u(66-15));
                render(left,nullptr);
            }
            ReleaseDC(nullptr,dc);
            assert(fits);
            board.setLanguage(L"");
            puts("PASS: 21 languages, switching, persistence, text widths");
            assert(!left.freeMove());
            toggle(SettingsWindow::SnapBox);
            toggle(SettingsWindow::HoverBox);
            toggle(SettingsWindow::IconsBox);
            assert(!board.snapping && !board.hoverLists && !board.hideIcons && left.freeMove());
            board.snapping=board.hoverLists=board.hideIcons=true;
            board.loadGeneral();
            assert(!board.snapping && !board.hoverLists && !board.hideIcons);
            window.refresh();
            toggle(SettingsWindow::SnapBox);toggle(SettingsWindow::HoverBox);toggle(SettingsWindow::IconsBox);
            assert(board.snapping && board.hoverLists && board.hideIcons);
            // The size boxes set every widget, and follow changes made in a menu.
            auto on=[&](int id) {return IsDlgButtonChecked(window.h,id)==BST_CHECKED;};
            assert(on(SettingsWindow::ListSizeBox) && !on(SettingsWindow::GridSizeBox));
            toggle(SettingsWindow::GridSizeBox);toggle(SettingsWindow::ListSizeBox);
            assert(left.gridSizes && !left.listSizes && board.gridSizes && !board.listSizes);
            assert(on(SettingsWindow::GridSizeBox) && GetPrivateProfileIntW(L"Panel",L"GridSizes",0,board.ini.c_str())==1);
            board.gridSizes=false;board.listSizes=true;board.loadGeneral();
            assert(board.gridSizes && !board.listSizes);
            left.execute(ShowSizes);window.refresh();
            assert(!left.gridSizes && !on(SettingsWindow::GridSizeBox));
            toggle(SettingsWindow::GridSizeBox);toggle(SettingsWindow::GridSizeBox);toggle(SettingsWindow::ListSizeBox);
            assert(!left.gridSizes && left.listSizes);
            savePicture(window.h,L"bin\\settings.bmp");
            toggle(IDCANCEL);
            assert(!window.h);
            left.execute(Settings);
            assert(window.h);
            board.settings.reset();
            puts("PASS: settings window, startup entry, general settings persistence");
        }
        rename(L"Vazgeçildi",VK_ESCAPE);
        assert(left.customTitle.empty());
        rename(dirs[0].c_str(),VK_RETURN);
        assert(left.customTitle.empty());
        rename(L"  \"İş\" = Şablonlar; [2026]  ",VK_RETURN);
        assert(left.heading()==L"\"İş\" = Şablonlar; [2026]");
        left.navigate(second);
        assert(left.heading()==L"\"İş\" = Şablonlar; [2026]");
        rename(L"  ",VK_RETURN);
        assert(left.heading()==dirs[1]);
        rename(L"\"İş\" = Şablonlar; [2026]",VK_RETURN);
        left.navigate(first);
        assert(waitFor(left,0));
        assert(left.transparency==ThemeDefault && left.blur);
        left.execute(ThemeMenu+LiquidGlass);
        left.execute(TransparencyMenu+4);
        left.execute(BlurOff);
        assert(board.create(second,false,left.h));
        auto& right=*board.widgets.back();
        assert(right.theme==LiquidGlass && right.customTitle.empty());
        assert(right.transparency==40 && !right.blur);
        right.execute(TransparencyMenu+8);
        right.execute(BlurOn);
        assert(left.transparency==40 && !left.blur);
        right.execute(ThemeMenu+Glassmorphism);
        assert(left.theme==LiquidGlass);
        assert(left.h!=right.h && waitFor(right,0));
        auto child=join(first,L"Yeni");
        assert(CreateDirectoryW(child.c_str(),nullptr));
        assert(waitFor(left,1) && right.count()==0);
        right.execute(List);
        assert(right.compact && !left.compact);
        right.execute(Pin);
        RECT window{};
        GetWindowRect(right.h,&window);
        LPARAM header=MAKELPARAM(window.right-right.u(100),window.top+right.u(20));
        LPARAM corner=MAKELPARAM(window.right-1,window.bottom-1);
        assert(SendMessageW(right.h,WM_NCHITTEST,0,header)==HTCLIENT);
        assert(SendMessageW(right.h,WM_NCHITTEST,0,corner)==HTCLIENT);
        right.execute(SizeMenu+3);
        assert(right.iconSize()==48 && right.row()==right.u(68));
        right.execute(Grid);
        assert(right.iconSize()==32);
        SendMessageW(right.h,WM_MOUSEWHEEL,MAKEWPARAM(MK_CONTROL,WHEEL_DELTA),0);
        assert(right.iconSize()==48 && right.row()==right.u(108));
        right.execute(List);
        assert(!left.locks && left.iconSize()==32);
        RECT expected{};
        GetWindowRect(right.h,&expected);
        board.saveLayout();
        assert(GetPrivateProfileIntW(L"Board",L"Count",0,board.ini.c_str())==2);
        for(auto& widget:board.widgets) DestroyWindow(widget->h);
        board.widgets.clear();
        assert(board.create(L"",true) && board.create(L"",true));
        assert(board.widgets[0]->customTitle==L"\"İş\" = Şablonlar; [2026]");
        assert(board.widgets[1]->heading()==dirs[1]);
        puts("PASS: custom title, cancel, reset, navigation and persistence");
        assert(board.widgets[0]->path==first && !board.widgets[0]->compact);
        assert(board.widgets[1]->path==second && board.widgets[1]->compact);
        assert(board.widgets[0]->theme==LiquidGlass && board.widgets[1]->theme==Glassmorphism);
        assert(board.widgets[0]->transparency==40 && !board.widgets[0]->blur);
        assert(board.widgets[1]->transparency==80 && board.widgets[1]->blur);
        puts("PASS: smooth text, transparency and blur rendering, inheritance and persistence");
        puts("PASS: theme rendering, inheritance and independent persistence");
        auto& restored=*board.widgets[1];
        assert(restored.locks==Panel::LockPlace && restored.iconSize()==48 && restored.gridSize==3);
        restored.execute(PinSize);
        assert(SendMessageW(restored.h,WM_NCHITTEST,0,header)==HTCLIENT);
        assert(SendMessageW(restored.h,WM_NCHITTEST,0,corner)==HTBOTTOMRIGHT);
        render(restored,nullptr);
        restored.execute(PinPosition);restored.execute(PinSize);
        assert(SendMessageW(restored.h,WM_NCHITTEST,0,header)==HTCAPTION);
        assert(SendMessageW(restored.h,WM_NCHITTEST,0,corner)==HTCLIENT);
        // Locked editing keeps the title, the folder and the widget itself.
        restored.execute(LockEditing);
        restored.execute(Rename);restored.execute(Choose);restored.execute(RemoveWidget);
        assert(!restored.titleEdit && board.widgets.size()==2 && restored.path==second);
        RECT words=restored.titleBox();
        assert(!restored.onTitle({words.left+3,words.top+10}));
        assert(!board.allPinned());
        restored.execute(PinAll);
        assert(board.allPinned() && board.widgets[0]->locks==Panel::LockPlace && restored.locks==7);
        assert(GetPrivateProfileIntW(L"Panel",L"Locks",0,board.ini.c_str())==3);
        restored.execute(PinAll);
        assert(!board.widgets[0]->locks && restored.locks==Panel::LockEdit);
        restored.execute(LockEditing);
        // The single switch of earlier versions means position and size.
        assert(WritePrivateProfileStringW(L"Panel2",L"Locks",nullptr,board.ini.c_str()));
        assert(WritePrivateProfileStringW(L"Panel2",L"Pinned",L"1",board.ini.c_str()));
        restored.load();
        assert(restored.locks==Panel::LockPlace);
        puts("PASS: separate position, size and editing locks, lock all, old setting");
        restored.execute(Pin);
        assert(SendMessageW(restored.h,WM_NCHITTEST,0,header)==HTCAPTION);
        assert(SendMessageW(restored.h,WM_NCHITTEST,0,corner)==HTBOTTOMRIGHT);
        puts("PASS: pin, unlock, per-widget grid and list icon settings, Ctrl+wheel");
        RECT actual{};
        GetWindowRect(board.widgets[1]->h,&actual);
        assert(EqualRect(&expected,&actual));
        board.widgets.front()->execute(RemoveWidget);
        board.retired.clear();
        assert(board.widgets.size()==1 && board.widgets.front()->path==second);
        assert(GetPrivateProfileIntW(L"Board",L"Count",0,board.ini.c_str())==1);
        DestroyWindow(board.widgets.front()->h);board.widgets.clear();
        assert(board.create(L"",true) && board.widgets.front()->path==second);
        {
            assert(board.createNote(board.widgets.front()->h) && board.widgets.size()==2);
            auto* paper=board.widgets.back().get();
            assert(paper->note && paper->noteEdit && !paper->busy && paper->heading()==tr(Text::Note));
            RECT size{};
            GetWindowRect(paper->h,&size);
            assert(size.right-size.left==paper->u(NoteSize) && paper->control({paper->u(20),paper->u(60)})==-1);
            // Typed text is stored while the editor is still open.
            for(wchar_t c:wstring(L"\"Süt\" \\n al\r\r  = ; [x] ğüş")) SendMessageW(paper->noteEdit,WM_CHAR,c,0);
            const wstring text=L"\"Süt\" \\n al\r\n\r\n  = ; [x] ğüş";
            assert(paper->noteText==text);
            SendMessageW(paper->noteEdit,WM_KEYDOWN,VK_ESCAPE,0);
            waitFor(*paper,-1,30);
            assert(!paper->noteEdit && paper->noteText==text);
            paper->execute(LockEditing);
            paper->editNote();
            assert(!paper->noteEdit && !paper->onNote({paper->u(30),paper->u(80)}));
            paper->execute(LockEditing);
            paper->execute(NoteColorMenu+3);
            for(int command:{int(Back),int(Up),int(Refresh),int(Views),int(Explorer),SizeMenu+4,ThemeMenu+Mica}) paper->execute(command);
            assert(paper->path.empty() && !paper->busy && !paper->compact && paper->theme==Classic);
            for(int look:{int(ThemeLook),TransparencyMenu+6}) {paper->execute(look);render(*paper,nullptr);}
            assert(board.createNote(paper->h) && board.widgets.back()->noteColor==3);
            auto* full=board.widgets.back().get();
            wstring lines;
            while(lines.size()+2<size_t(NoteLimit)) lines+=L"\\\r\n";
            SetWindowTextW(full->noteEdit,lines.c_str());
            full->finishNote();
            assert(full->limit()>0);
            full->setScroll(full->limit());
            render(*full,nullptr);
            // Click into the scrolled text.
            SendMessageW(full->h,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(full->u(30),full->u(80)));
            assert(full->noteEdit);
            full->finishNote();
            assert(full->noteText==lines);
            board.saveLayout();
            for(auto& widget:board.widgets) DestroyWindow(widget->h);
            board.widgets.clear();
            for(int i=0;i<3;++i) assert(board.create(L"",true));
            assert(!board.widgets[0]->note && board.widgets[1]->noteText==text && board.widgets[2]->noteText==lines);
            assert(board.widgets[1]->noteColor==3 && board.widgets[1]->transparency==60 && board.widgets[1]->note);
            // A folder that moves into a note's section must not become a note.
            assert(board.create(second));
            board.saveLayout();
            board.widgets[1]->execute(RemoveWidget);
            board.widgets[1]->execute(RemoveWidget);
            board.retired.clear();
            assert(board.widgets.size()==2 && !board.widgets[1]->note);
            assert(GetPrivateProfileIntW(L"Panel2",L"Note",0,board.ini.c_str())==0);
            wchar_t remains[8]{};
            assert(!GetPrivateProfileStringW(L"Panel2",L"Text",L"",remains,8,board.ini.c_str()));
            board.widgets[1]->execute(RemoveWidget);
            board.retired.clear();
            puts("PASS: sticky notes: typing, colors, scrolling, long text, persistence, removal");
        }
        {
            // One coloured quarter per corner, stored with every camera rotation.
            vector<DWORD> warm(8);
            drawPhotoCard(warm.data(),4,2,96,0,nullptr,L"",L"",0); // starts GDI+
            const auto file=join(folder,L"Foto ğ.jpg");
            const char* corners[]={"","RG","GR","WB","BW","RB","BR","WG","GW"};
            CLSID jpeg{0x557cf401,0x1a04,0x11d3,{0x9a,0x73,0x00,0x00,0xf8,0x1e,0xf3,0x2e}};
            for(USHORT orientation=1;orientation<=8;++orientation) {
                Gdiplus::Bitmap source(600,400,PixelFormat24bppRGB);
                {
                    Gdiplus::Graphics g(&source);
                    const Gdiplus::Color colors[]={{255,0,0},{0,255,0},{0,0,255},{255,255,255}};
                    for(int i=0;i<4;++i) {
                        Gdiplus::SolidBrush brush(colors[i]);
                        g.FillRectangle(&brush,i%2*300,i/2*200,300,200);
                    }
                }
                Gdiplus::PropertyItem item{0x0112,2,PropertyTagTypeShort,&orientation};
                assert(source.SetPropertyItem(&item)==Gdiplus::Ok);
                assert(source.Save(file.c_str(),&jpeg)==Gdiplus::Ok);
                auto image=decodePhoto(file);
                assert(image && image->width==(orientation>4?400:600) && image->height==(orientation>4?600:400));
                auto name=[&](int x,int y) {
                    DWORD c=image->pixels[size_t(y)*image->width+x];
                    bool r=((c>>16)&255)>128,g=((c>>8)&255)>128,b=(c&255)>128;
                    return r&&g&&b?'W':r?'R':g?'G':'B';
                };
                if(name(50,50)!=corners[orientation][0] || name(image->width-50,50)!=corners[orientation][1])
                    printf("orientation %d: %c%c, expected %s\n",orientation,name(50,50),name(image->width-50,50),corners[orientation]);
                assert(name(50,50)==corners[orientation][0] && name(image->width-50,50)==corners[orientation][1]);
            }
            assert(!decodePhoto(join(folder,L"yok.jpg")));
            auto wait=[&](Panel& panel) {
                for(int i=0;i<150 && panel.photoBusy;++i) waitFor(panel,-1,20);
                assert(!panel.photoBusy);
            };
            HWND source=board.widgets.front()->h;
            assert(board.create(file,false,source,Kind::Photo) && board.create(L"",false,source,Kind::Photo));
            Panel& card=*board.widgets[1];
            Panel& blank=*board.widgets[2];
            assert(card.photo && card.photoTilt!=blank.photoTilt);
            wait(card);wait(blank);
            // Orientation 8 made this photo portrait; the window follows its shape.
            assert(card.photoImage && !blank.photoImage && card.height>card.width);
            RECT shown=card.photoLayout().image;
            double ratio=double(shown.right-shown.left)/(shown.bottom-shown.top);
            assert(std::abs(ratio-2.0/3)<0.02);
            vector<DWORD> pixels(size_t(card.width)*card.height);
            drawPhotoCard(pixels.data(),card.width,card.height,card.dpi,card.photoTilt,card.photoImage.get(),L"Yaz",L"",0);
            assert(!pixels.front() && !pixels.back());
            assert((pixels[size_t(card.height/2)*card.width+card.width/2]>>24)==255);
            render(card,nullptr);render(blank,nullptr);
            RECT caption=card.titleBox(),placed{};
            LPARAM at=MAKELPARAM((caption.left+caption.right)/2,(caption.top+caption.bottom)/2);
            SendMessageW(card.h,WM_LBUTTONDOWN,MK_LBUTTON,at);SendMessageW(card.h,WM_LBUTTONUP,0,at);
            assert(card.titleEdit);
            SetWindowTextW(card.titleEdit,L"Yaz tatili");
            SendMessageW(card.titleEdit,WM_KEYDOWN,VK_RETURN,0);
            waitFor(card,-1,30);
            assert(card.customTitle==L"Yaz tatili");
            GetWindowRect(card.h,&placed);
            assert(SendMessageW(card.h,WM_NCHITTEST,0,MAKELPARAM(placed.left+card.width/2,placed.top+card.height/2))==HTCLIENT);
            assert(SendMessageW(card.h,WM_NCHITTEST,0,MAKELPARAM(placed.right-2,placed.bottom-2))==HTBOTTOMRIGHT);
            for(int command:{int(Back),int(Up),int(Views),int(Explorer),SizeMenu+4,ThemeMenu+Classic,TransparencyMenu+5}) card.execute(command);
            assert(card.path==file && !card.compact && card.transparency==ThemeDefault);
            card.execute(Tilted);
            assert(!card.photoTilt);
            board.saveLayout();
            for(auto& widget:board.widgets) DestroyWindow(widget->h);
            board.widgets.clear();
            for(int i=0;i<3;++i) assert(board.create(L"",true));
            Panel& again=*board.widgets[1];
            wait(again);
            RECT restoredAt{};
            GetWindowRect(again.h,&restoredAt);
            assert(again.photo && again.photoImage && !again.photoTilt && again.customTitle==L"Yaz tatili");
            assert(EqualRect(&placed,&restoredAt) && board.widgets[2]->photo && board.widgets[2]->path.empty());
            // The file is not kept open, and removing the widget leaves it alone.
            board.widgets[2]->execute(RemoveWidget);
            again.execute(RemoveWidget);
            board.retired.clear();
            assert(board.widgets.size()==1 && DeleteFileW(file.c_str()));
            puts("PASS: photos: camera rotation, shape, caption, tilt, persistence, removal");
        }
        {
            // Two invented monitors, the second one smaller and to the left.
            Board desk;
            desk.hidden=true;
            desk.ini=join(folder,L"monitors.ini");
            // Without this mark, folder names depend on the system's code page.
            HANDLE saved=CreateFileW(desk.ini.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
            assert(saved!=INVALID_HANDLE_VALUE);
            WORD mark=0xfeff;DWORD done;
            assert(WriteFile(saved,&mark,sizeof mark,&done,nullptr));CloseHandle(saved);
            const Monitor one{L"ONE",{0,0,2000,1200},{0,0,2000,1160},true},two{L"TWO",{-1200,100,0,900},{-1200,100,0,860},false};
            desk.testMonitors={one,two};
            auto rect=[](const Panel& p) {RECT r{};GetWindowRect(p.h,&r);return r;};
            auto same=[](const RECT& a,const RECT& b) {return EqualRect(&a,&b)!=FALSE;};
            auto drag=[&](Panel& p,RECT to) {p.moveOrigin=rect(p);p.moveTo(to);desk.moved(&p);p.save();};
            assert(desk.create(first) && desk.create(second) && desk.create(L"",false,nullptr,Kind::Note));
            Panel &a=*desk.widgets[0],&b=*desk.widgets[1],&memo=*desk.widgets[2];
            const RECT ra{20,20,520,420},rb{536,20,1036,420};
            drag(a,ra);drag(b,rb);drag(memo,{-1100,200,-800,460});
            // The real monitor at that position may have another DPI and resize it.
            const RECT own=rect(memo);
            assert(a.place.monitor==L"ONE" && memo.place.monitor==L"TWO" && desk.mirrors.empty());
            // An unplugged monitor's widget comes over, and returns with it.
            desk.testMonitors={one};desk.monitorsChanged();
            assert(memo.displaced && rect(memo).left>=0 && same(rect(a),ra));
            desk.saveLayout();
            desk.testMonitors={two,one};desk.monitorsChanged();
            assert(!memo.displaced && same(rect(memo),own));
            // Also when the program starts without it.
            desk.testMonitors={one};
            for(auto& w:desk.widgets) DestroyWindow(w->h);
            desk.widgets.clear();
            for(int i=0;i<3;++i) assert(desk.create(L"",true));
            assert(desk.widgets[2]->displaced && same(rect(*desk.widgets[0]),ra));
            desk.testMonitors={one,two};desk.monitorsChanged();
            assert(same(rect(*desk.widgets[2]),own));
            // Mirroring copies the main monitor and hides the other's own widgets.
            desk.setMirror(true);desk.saveGeneral();
            assert(desk.mirrors.size()==2 && desk.widgets[2]->parked && !desk.widgets[0]->parked);
            Panel &left1=*desk.widgets[0],&copy1=*desk.mirrors[0],&copy2=*desk.mirrors[1];
            assert(copy1.original==&left1 && copy1.path==first && copy2.path==second);
            RECT common{},c1=rect(copy1),c2=rect(copy2);
            assert(!IntersectRect(&common,&c1,&c2) && c1.left>=-1200 && c2.right<=0 && c1.bottom<=860);
            // Changes go both ways.
            copy1.execute(List);copy1.execute(ThemeMenu+Acrylic);copy1.execute(SortMenu+BySize);
            assert(left1.compact && left1.theme==Acrylic && left1.sortKey==BySize && !desk.widgets[1]->compact);
            left1.execute(Pin);assert(copy1.locks==Panel::LockPlace);left1.execute(Pin);
            copy1.execute(Open,second,true);assert(left1.path==second && left1.away());
            left1.execute(GoHome);assert(copy1.path==first && !copy1.away());
            // Moving a copy moves the original. Neither leaves its monitor.
            drag(copy1,{-300,600,-300+(c1.right-c1.left),600+(c1.bottom-c1.top)});
            assert(rect(left1).left>1000 && rect(left1).right<=2000 && rect(left1).right-rect(left1).left==500);
            assert(std::abs(rect(copy1).right-0)<=2 && std::abs(rect(left1).right-2000)<=2);
            drag(left1,{-900,300,-400,700});assert(rect(left1).left==0 && desk.mirrors.size()==2);
            // New notes appear on both, and typing reaches the other one.
            assert(desk.createNote(copy1.h) && desk.widgets.size()==4 && desk.mirrors.size()==3);
            Panel& paper=*desk.mirrors.back();
            assert(paper.noteEdit && !desk.widgets[3]->noteEdit && desk.widgets[3]->place.monitor==L"ONE");
            for(wchar_t ch:wstring(L"Süt")) SendMessageW(paper.noteEdit,WM_CHAR,ch,0);
            paper.finishNote();
            assert(desk.widgets[3]->noteText==L"Süt");
            paper.execute(NoteColorMenu+2);assert(desk.widgets[3]->noteColor==2);
            for(auto& p:desk.mirrors) render(*p,nullptr);
            desk.settings.reset();
            // Removing a copy removes the widget.
            desk.remove(&paper);assert(desk.widgets.size()==3 && desk.mirrors.size()==2);
            desk.retired.clear();
            desk.testMonitors={one};desk.monitorsChanged();
            assert(desk.mirrors.empty() && desk.widgets[2]->parked);
            desk.testMonitors={one,two};desk.monitorsChanged();assert(desk.mirrors.size()==2);
            desk.mirror=false;desk.loadGeneral();assert(desk.mirror);
            desk.setMirror(false);
            assert(desk.mirrors.empty() && !desk.widgets[2]->parked && same(rect(*desk.widgets[2]),own));
            desk.retired.clear();
            for(auto& w:desk.widgets) DestroyWindow(w->h);
            desk.widgets.clear();
            selectLanguage(L"tr");
            assert(DeleteFileW(desk.ini.c_str()));
            puts("PASS: monitors: remembered places, unplugging, mirroring in both directions");
        }
        {
            // Dates and sizes in the list, and every order.
            const auto place=join(folder,L"Sıra"),sub1=join(place,L"Klasör 1"),sub2=join(place,L"Klasör 2");
            for(const auto& d:{place,sub1,sub2}) assert(CreateDirectoryW(d.c_str(),nullptr));
            auto write=[&](const wchar_t* name,DWORD size,WORD day) {
                HANDLE f=CreateFileW(join(place,name).c_str(),GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
                assert(f!=INVALID_HANDLE_VALUE);
                SetFilePointer(f,LONG(size),nullptr,FILE_BEGIN);assert(SetEndOfFile(f));
                SYSTEMTIME when{2025,3,0,day,12,30,0,0};
                FILETIME time{};
                assert(SystemTimeToFileTime(&when,&time) && SetFileTime(f,nullptr,nullptr,&time));
                CloseHandle(f);
            };
            write(L"a2.txt",3000,5);write(L"a10.jpg",5000000,1);write(L"b.txt",3000,9);write(L"c.jpg",0,7);
            assert(board.create(place,false,board.widgets.front()->h));
            Panel& list=*board.widgets.back();
            assert(waitFor(list,6));
            auto order=[&] {
                wstring result;
                for(int i=2;i<list.count();++i) result+=list.model.files[i].name+L" ";
                assert(list.model.files[0].dir && list.model.files[1].dir);
                return result;
            };
            assert(shownName({L"Oyun.lnk"})==L"Oyun" && shownName({L"Site.v2.URL"})==L"Site.v2");
            assert(shownName({L"a.lnk.txt"})==L"a.lnk.txt" && shownName({L".lnk"})==L".lnk" && shownName({L"k.lnk",true})==L"k.lnk");
            assert(list.control({list.u(26),list.u(27)})==-1 && list.titleBox().left==list.u(16));
            const int gridTop=list.top();
            assert(list.control({list.u(60),list.u(68)})==-1);
            list.execute(List);
            SetWindowPos(list.h,nullptr,0,0,list.u(464),list.u(373),SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
            assert(list.top()>gridTop && list.columns().time && list.columns().size);
            assert(order()==L"a2.txt a10.jpg b.txt c.jpg ");
            auto press=[&](int key,UINT message=WM_LBUTTONDOWN) {
                RECT r=list.column(key);
                POINT at{(r.left+r.right)/2,(r.top+r.bottom)/2},screen=at;
                ClientToScreen(list.h,&screen);
                assert(SendMessageW(list.h,WM_NCHITTEST,0,MAKELPARAM(screen.x,screen.y))==HTCLIENT);
                SendMessageW(list.h,message,MK_LBUTTON,MAKELPARAM(at.x,at.y));
                SendMessageW(list.h,WM_LBUTTONUP,0,MAKELPARAM(at.x,at.y));
            };
            list.pickOnly(2);
            press(ByName);assert(order()==L"c.jpg b.txt a10.jpg a2.txt " && list.model.files[0].name==L"Klasör 2");
            // The selection follows the file.
            assert(list.picked==std::set<int>{5} && list.sel==5);
            press(BySize);assert(order()==L"a10.jpg a2.txt b.txt c.jpg " && list.model.files[0].name==L"Klasör 1");
            press(BySize,WM_LBUTTONDBLCLK);assert(order()==L"c.jpg a2.txt b.txt a10.jpg ");
            press(ByDate);assert(order()==L"b.txt c.jpg a2.txt a10.jpg " && list.sortDown);
            render(list,L"bin\\details.bmp");
            assert(GetPrivateProfileIntW(list.section.c_str(),L"Sort",0,board.ini.c_str())==ByDate);
            assert(GetPrivateProfileIntW(list.section.c_str(),L"SortDown",0,board.ini.c_str())==1);
            list.sortKey=ByName;list.sortDown=false;list.load();assert(list.sortKey==ByDate && list.sortDown);
            // A written file updates its size and its place.
            write(L"a10.jpg",7000,20);
            for(int i=0;i<150 && list.model.files[2].name!=L"a10.jpg";++i) waitFor(list,-1,20);
            assert(order()==L"a10.jpg b.txt c.jpg a2.txt " && list.model.files[2].size==7000);
            list.execute(SortUp);assert(order()==L"a2.txt c.jpg b.txt a10.jpg ");
            list.execute(SortMenu+ByType);assert(order()==L"a10.jpg c.jpg a2.txt b.txt ");
            list.execute(Grid);assert(order()==L"a10.jpg c.jpg a2.txt b.txt " && list.top()==gridTop);
            list.execute(List);
            SetWindowPos(list.h,nullptr,0,0,list.u(MinWidth),list.u(300),SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
            assert(!list.columns().time);
            render(list,L"bin\\details-narrow.bmp");
            assert(dateText(0,true).empty() && !dateText(list.model.files[2].time,true).empty());
            // Folder sizes include hidden files and subfolders, but no linked folders.
            const auto deep=join(sub2,L"İç"),link=join(sub1,L"Bağlantı");
            assert(CreateDirectoryW(deep.c_str(),nullptr));
            write(L"Klasör 2\\x.bin",4000,2);write(L"Klasör 2\\İç\\y.bin",6000,2);write(L"Klasör 1\\z.bin",500,2);
            assert(SetFileAttributesW(join(deep,L"y.bin").c_str(),FILE_ATTRIBUTE_HIDDEN));
            assert(!_wsystem((L"mklink /J \""+link+L"\" \""+sub2+L"\" >nul").c_str()));
            auto sized=[&](ULONGLONG one,ULONGLONG two) {
                auto matches=[&] {
                    int good=0;
                    for(const auto& f:list.model.files)
                        good+=f.sized && ((f.name==L"Klasör 1" && f.size==one) || (f.name==L"Klasör 2" && f.size==two));
                    return good==2;
                };
                for(int i=0;i<250 && !(matches() && list.sizer.idle());++i) waitFor(list,-1,20);
                return matches();
            };
            list.execute(Refresh);assert(sized(500,10000));
            assert(list.sizeLabel(list.model.files[0])==sizeText(500));
            list.execute(SortMenu+BySize);
            assert(list.sortDown && list.model.files[0].name==L"Klasör 2" && list.model.files[1].dir);
            // A new measurement also corrects the order.
            write(L"Klasör 1\\z.bin",90000,2);
            list.execute(Refresh);assert(sized(90000,10000));
            assert(list.model.files[0].name==L"Klasör 1");
            // The home button appears only away from the widget's own folder.
            const auto homeAt=[&] {RECT r=list.action(GoHome);return POINT{(r.left+r.right)/2,(r.top+r.bottom)/2};};
            assert(list.home==place && !list.away() && list.control(homeAt())!=GoHome);
            const LONG wide=list.titleBox().right;
            list.execute(Open,sub2,true);assert(waitFor(list,2) && list.away() && list.titleBox().right<wide);
            list.execute(Open,deep,true);assert(waitFor(list,0) && list.control(homeAt())==GoHome);
            render(list,L"bin\\home.bmp");
            // The folder survives a restart, also inside a subfolder.
            list.home.clear();list.load();assert(list.home==place && list.path==deep && list.away());
            SendMessageW(list.h,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(homeAt().x,homeAt().y));
            assert(waitFor(list,6) && list.path==place && !list.away());
            list.execute(Back);assert(waitFor(list,0) && list.path==deep);
            SendMessageW(list.h,WM_SYSKEYDOWN,VK_HOME,0);assert(waitFor(list,6) && list.path==place);
            assert(WritePrivateProfileStringW(list.section.c_str(),L"Home",nullptr,board.ini.c_str()));
            list.home.clear();list.load();assert(list.home==place);
            {
                // A half-transparent black dot on glass only darkens what is behind it.
                ThemeSurface glass;
                glass.apply(list.h,Mica,60,true,palettes[Mica]);
                BITMAPINFO info{};
                auto& b=info.bmiHeader;
                b.biSize=sizeof b;b.biWidth=40;b.biHeight=-40;b.biPlanes=1;b.biBitCount=32;
                void* bits=nullptr;
                HDC dc=CreateCompatibleDC(nullptr);
                HBITMAP bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);
                auto old=SelectObject(dc,bitmap);
                auto pixels=static_cast<DWORD*>(bits);
                glass.background(pixels,40,40,96);
                const DWORD before=pixels[20*40+20]>>24;
                assert(glass.image(dc,20,20,1,{0x40000000}) && glass.image(dc,22,20,1,{0xff102030}));
                glass.composite(pixels,true);
                const DWORD soft=pixels[20*40+20]>>24;
                assert(before<150 && soft>before && soft<before+64 && pixels[20*40+22]==0xff102030);
                SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);
            }
            // Each view has its own switch.
            assert(list.showsSizes() && list.columns().size);
            list.execute(ShowSizes);assert(!list.showsSizes() && !list.columns().size && list.control({list.width-list.u(40),list.u(68)})!=ColumnMenu+BySize);
            list.execute(Grid);assert(!list.showsSizes());
            const int plain=list.row();
            list.execute(ShowSizes);assert(list.showsSizes() && list.row()>plain);
            SetWindowPos(list.h,nullptr,0,0,list.u(464),list.u(373),SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
            waitFor(list,-1,300);
            render(list,L"bin\\grid-sizes.bmp");
            {const auto look=list.theme;list.execute(ThemeMenu+LiquidGlass);render(list,L"bin\\grid-sizes-light.bmp");list.execute(ThemeMenu+look);}
            list.listSizes=true;list.gridSizes=false;list.load();assert(!list.listSizes && list.gridSizes);
            list.execute(List);list.execute(ShowSizes);
            waitFor(list,-1,100);
            render(list,L"bin\\details-sizes.bmp");
            assert(RemoveDirectoryW(link.c_str()));
            for(const auto& f:{join(sub2,L"x.bin"),join(deep,L"y.bin"),join(sub1,L"z.bin")}) assert(DeleteFileW(f.c_str()));
            assert(RemoveDirectoryW(deep.c_str()));
            board.remove(&list);board.retired.clear();
            for(auto name:{L"a2.txt",L"a10.jpg",L"b.txt",L"c.jpg"}) assert(DeleteFileW(join(place,name).c_str()));
            for(const auto& d:{sub1,sub2,place}) assert(RemoveDirectoryW(d.c_str()));
            puts("PASS: date and size columns, sorting, live sizes, saved order, folder sizes, home folder");
        }
        {
            const auto from=join(folder,L"Kaynak ğ"),to=join(folder,L"Hedef"),inside=join(to,L"Alt");
            for(const auto& d:{from,to,inside}) assert(CreateDirectoryW(d.c_str(),nullptr));
            auto make=[](const wstring& name) {
                auto f=CreateFileW(name.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
                assert(f!=INVALID_HANDLE_VALUE);CloseHandle(f);
            };
            auto exists=[](const wstring& name) {return GetFileAttributesW(name.c_str())!=INVALID_FILE_ATTRIBUTES;};
            make(join(from,L"bir.txt"));make(join(from,L"iki.txt"));make(join(from,L"üç.png"));
            HWND source=board.widgets.front()->h;
            assert(board.create(to,false,source));
            Panel& target=*board.widgets.back();
            assert(waitFor(target,1) && target.dropTarget);
            {
                ShellMenu menu;
                assert(menu.populate(target.h,{join(from,L"bir.txt"),join(from,L"iki.txt")}));
            }
            auto screen=[](Panel& panel,int x,int y) {POINT p{x,y};ClientToScreen(panel.h,&p);return POINTL{p.x,p.y};};
            constexpr DWORD all=DROPEFFECT_COPY|DROPEFFECT_MOVE|DROPEFFECT_LINK;
            auto dropFiles=[&](Panel& panel,const vector<wstring>& files,DWORD keys,POINTL at) {
                auto object=shellItemObject<IDataObject>(panel.h,files);
                assert(object);
                DWORD effect=all;
                assert(SUCCEEDED(panel.dropTarget->DragEnter(object.Get(),keys|MK_LBUTTON,at,&effect)));
                effect=all;
                assert(SUCCEEDED(panel.dropTarget->DragOver(keys|MK_LBUTTON,at,&effect)));
                render(panel,nullptr);
                if(effect==DROPEFFECT_NONE) {panel.dropTarget->DragLeave();return effect;}
                DWORD shown=effect;
                effect=all;
                assert(SUCCEEDED(panel.dropTarget->Drop(object.Get(),keys,at,&effect)));
                assert(!panel.dropping && panel.dropItem==-1);
                return shown;
            };
            auto drop=[&](Panel& panel,const wstring& file,DWORD keys,POINTL at) {return dropFiles(panel,{file},keys,at);};
            auto settle=[&](const wstring& name) {
                for(int i=0;i<150 && !exists(name);++i) waitFor(target,-1,20);
                assert(exists(name));
            };
            POINTL empty=screen(target,target.width/2,target.bottom()-target.u(4));
            // The same drive moves, Ctrl copies, a subfolder takes the file itself.
            assert(drop(target,join(from,L"bir.txt"),0,empty)==DROPEFFECT_MOVE);
            settle(join(to,L"bir.txt"));
            assert(waitFor(target,2) && !exists(join(from,L"bir.txt")));
            assert(drop(target,join(from,L"iki.txt"),MK_CONTROL,empty)==DROPEFFECT_COPY);
            settle(join(to,L"iki.txt"));
            assert(waitFor(target,3) && exists(join(from,L"iki.txt")));
            RECT sub=target.box(0);
            POINTL onSub=screen(target,(sub.left+sub.right)/2,(sub.top+sub.bottom)/2);
            assert(target.model.files[0].name==L"Alt");
            assert(drop(target,join(to,L"bir.txt"),0,empty)==DROPEFFECT_NONE);
            assert(drop(target,inside,0,onSub)==DROPEFFECT_NONE);
            assert(drop(target,to,0,onSub)==DROPEFFECT_NONE);
            assert(drop(target,join(to,L"bir.txt"),0,onSub)==DROPEFFECT_MOVE);
            settle(join(inside,L"bir.txt"));
            assert(waitFor(target,2));
            // Pressing without moving far must not start a drag.
            LPARAM press=MAKELPARAM((sub.left+sub.right)/2,(sub.top+sub.bottom)/2);
            SendMessageW(target.h,WM_LBUTTONDOWN,MK_LBUTTON,press);
            assert(target.itemPress && target.sel==0);
            SendMessageW(target.h,WM_MOUSEMOVE,MK_LBUTTON,press+1);
            SendMessageW(target.h,WM_LBUTTONUP,0,press);
            assert(!target.itemPress && !target.dragging);

            {
                // Several files at once: here "Alt", "a.txt", "b.txt", "iki.txt".
                make(join(to,L"a.txt"));make(join(to,L"b.txt"));
                assert(waitFor(target,4));
                using Set=std::set<int>;
                auto point=[&](int i) {RECT r=target.box(i);return MAKELPARAM((r.left+r.right)/2,(r.top+r.bottom)/2);};
                auto down=[&](int i,WPARAM keys) {SendMessageW(target.h,WM_LBUTTONDOWN,MK_LBUTTON|keys,point(i));};
                auto up=[&](int i) {SendMessageW(target.h,WM_LBUTTONUP,0,point(i));};
                auto click=[&](int i,WPARAM keys=0) {down(i,keys);up(i);};
                click(1);assert(target.picked==Set{1});
                click(3,MK_CONTROL);assert((target.picked==Set{1,3}));
                down(3,MK_CONTROL);assert((target.picked==Set{1,3}));
                up(3);assert(target.picked==Set{1});
                SendMessageW(target.h,WM_LBUTTONDBLCLK,MK_LBUTTON|MK_CONTROL,point(3));up(3);
                assert((target.picked==Set{1,3}));
                click(1);assert(target.picked==Set{1});
                click(3,MK_SHIFT);assert((target.picked==Set{1,2,3}));
                click(0,MK_SHIFT);assert((target.picked==Set{0,1}));
                click(3,MK_SHIFT|MK_CONTROL);assert((target.picked==Set{0,1,2,3}));
                // Pressing a selected item keeps the group until the release.
                down(2,0);assert(target.picked.size()==4);up(2);assert(target.picked==Set{2});
                target.focus(1);target.focus(2,true);target.focus(3,true);
                assert((target.picked==Set{1,2,3}));
                target.focus(2,true);assert((target.picked==Set{1,2}));
                target.execute(Views);assert((target.picked==Set{1,2}));target.execute(Views);
                target.execute(SelectAll);assert(target.picked.size()==4);
                render(target,nullptr);
                SendMessageW(target.h,WM_KEYDOWN,VK_ESCAPE,0);assert(target.picked.empty());
                // Check boxes select one by one without a key, in both views.
                for(int view:{int(Grid),int(List)}) {
                    target.execute(view);
                    auto at=[&](int i) {RECT r=target.tick(i);return MAKELPARAM((r.left+r.right)/2,(r.top+r.bottom)/2);};
                    auto check=[&](int i,UINT message=WM_LBUTTONDOWN,WPARAM keys=0) {
                        SendMessageW(target.h,message,MK_LBUTTON|keys,at(i));SendMessageW(target.h,WM_LBUTTONUP,0,at(i));
                    };
                    target.pickOnly(-1);
                    check(0);check(2);assert((target.picked==Set{0,2}));
                    check(3,WM_LBUTTONDBLCLK);assert((target.picked==Set{0,2,3}));
                    SendMessageW(target.h,WM_MOUSEMOVE,0,at(1));
                    assert(target.hover==1 && target.tickHover);
                    render(target,view==Grid?L"bin\\ticks-grid.bmp":L"bin\\ticks-list.bmp");
                    check(2);assert((target.picked==Set{0,3}));
                    check(1,WM_LBUTTONDOWN,MK_SHIFT);assert((target.picked==Set{0,1,2,3}));
                    SendMessageW(target.h,WM_MOUSEMOVE,0,point(1));assert(!target.tickHover);
                    click(1);assert(target.picked==Set{1});
                }
                target.execute(Grid);
                // The selection follows the files when the folder changes.
                click(1);click(3,MK_CONTROL);
                make(join(to,L"aa.txt"));assert(waitFor(target,5));
                assert((target.pickedPaths()==vector<wstring>{join(to,L"a.txt"),join(to,L"iki.txt")}));
                assert(DeleteFileW(join(to,L"aa.txt").c_str()));assert(waitFor(target,4));
                // A rectangle from the empty space, in the list view.
                target.execute(List);
                SetWindowPos(target.h,nullptr,0,0,target.u(400),target.u(420),SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
                RECT upper=target.box(1),last=target.box(3);
                LPARAM below=MAKELPARAM(target.u(60),last.bottom+target.u(20)),above=MAKELPARAM(target.u(200),upper.top+target.u(5));
                assert(last.bottom+target.u(20)<target.bottom());
                SendMessageW(target.h,WM_LBUTTONDOWN,MK_LBUTTON,below);
                assert(target.banding && target.picked.empty());
                SendMessageW(target.h,WM_MOUSEMOVE,MK_LBUTTON,above);
                assert((target.picked==Set{1,2,3}));
                render(target,L"bin\\band.bmp");
                SendMessageW(target.h,WM_LBUTTONUP,0,above);
                assert(!target.banding && (target.picked==Set{1,2,3}));
                SendMessageW(target.h,WM_LBUTTONDOWN,MK_LBUTTON|MK_CONTROL,below);
                SendMessageW(target.h,WM_LBUTTONUP,0,below);
                assert(target.picked.size()==3);
                target.execute(Grid);
                // The whole selection moves into the subfolder, but not into itself.
                RECT alt=target.box(0);
                POINTL onAlt=screen(target,(alt.left+alt.right)/2,(alt.top+alt.bottom)/2);
                const auto group=target.pickedPaths();
                assert(group.size()==3);
                assert(dropFiles(target,{inside,join(to,L"a.txt")},0,onAlt)==DROPEFFECT_NONE);
                assert(dropFiles(target,{join(to,L"a.txt"),join(to,L"b.txt")},0,onAlt)==DROPEFFECT_MOVE);
                settle(join(inside,L"a.txt"));settle(join(inside,L"b.txt"));
                assert(waitFor(target,2));
                assert(target.pickedPaths()==vector<wstring>{join(to,L"iki.txt")});
                for(const auto& f:{L"a.txt",L"b.txt"}) assert(DeleteFileW(join(inside,f).c_str()));
                SendMessageW(target.h,WM_LBUTTONDOWN,MK_LBUTTON,below);
                SendMessageW(target.h,WM_LBUTTONUP,0,below);
                puts("PASS: multiple selection: check boxes, Ctrl, Shift, rectangle, select all, live changes, group move");
            }
            assert(board.create(L"",false,source,Kind::Photo) && board.createNote(source));
            Panel& card=*board.widgets[board.widgets.size()-2];
            Panel& paper=*board.widgets.back();
            POINTL middle=screen(card,card.width/2,card.height/2);
            assert(drop(card,join(from,L"iki.txt"),0,middle)==DROPEFFECT_NONE);
            card.locks=Panel::LockEdit;
            assert(drop(card,join(from,L"üç.png"),0,middle)==DROPEFFECT_NONE);
            card.locks=0;
            assert(drop(card,join(from,L"üç.png"),0,middle)==DROPEFFECT_COPY);
            // Windows may return the drive letter in the other case.
            assert(!_wcsicmp(card.path.c_str(),join(from,L"üç.png").c_str()) && exists(card.path));
            // A folder added from a note has nothing to inherit but the settings.
            board.gridSizes=true;
            assert(board.create(to,false,paper.h) && board.widgets.back()->gridSizes);
            board.gridSizes=false;
            board.remove(board.widgets.back().get());
            paper.finishNote();
            paper.acceptDrop({},L"ilk\nsatır");paper.acceptDrop({},L"son");
            assert(paper.noteText==L"ilk\r\nsatır\r\nson");
            paper.acceptDrop({},wstring(size_t(NoteLimit)*2,L'x'));
            assert(paper.noteText.size()==size_t(NoteLimit));
            for(int i=0;i<150 && card.photoBusy;++i) waitFor(card,-1,20);
            while(board.widgets.size()>1) board.remove(board.widgets.back().get());
            board.retired.clear();
            for(const auto& f:{join(inside,L"bir.txt"),join(to,L"iki.txt"),join(from,L"iki.txt"),join(from,L"üç.png")})
                assert(DeleteFileW(f.c_str()));
            for(const auto& d:{inside,to,from}) assert(RemoveDirectoryW(d.c_str()));
            puts("PASS: Windows menu, drop to move and copy, subfolders, photos, notes");
        }
        DestroyWindow(board.widgets.front()->h);board.widgets.clear();
        assert(RemoveDirectoryW(child.c_str()));
        assert(DeleteFileW(board.ini.c_str()));
        puts("PASS: legacy settings, independent widgets, live updates, layout restore, widget removal");
    }
    for(const auto& f:files) DeleteFileW(join(folder,f).c_str());
    for(const auto& d:dirs) RemoveDirectoryW(join(folder,d).c_str());
    assert(RemoveDirectoryW(folder.c_str()));
    OleUninitialize();
    puts("PASS: enumeration, sort, add, rename, delete, open, back, modes, scroll, error recovery");
    return 0;
}
