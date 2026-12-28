// WinFolderView — C++17 / Win32
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <commctrl.h>
#include <commoncontrols.h>
#include <wrl/client.h>
#include <dwmapi.h>
#include <algorithm>
#include <memory>
#include <string>
#include <thread>
#include <mutex>
#include <set>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <utility>
#include <cwctype>
#include <cstdlib>
#include <cmath>
#include "themes.h"
#include "languages.h"
#include "version.h"
#include "photo.h"

#pragma comment(linker,"/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
using std::wstring;
using std::vector;
constexpr UINT Updated=WM_APP+1, Tray=WM_APP+2, Icons=WM_APP+3;
constexpr UINT AddRequest=WM_APP+4, DesktopOrderChanged=WM_APP+5;
constexpr UINT DesktopFallbackTimer=1, HoverTimer=2, LeaveTimer=3, NoteTimer=4, BandTimer=5, SizeTimer=6, MonitorTimer=7;
constexpr DWORD SizeRetry=10000, SizeAge=120000; // milliseconds
constexpr UINT OpenFlyoutItem=WM_APP+6, ShowShellMenu=WM_APP+7;
constexpr UINT TitleEdited=WM_APP+8, PhotoReady=WM_APP+9, FolderSized=WM_APP+10;
constexpr size_t OpenWithoutAsking=15; // the same limit as File Explorer
constexpr int IconSizes[]={16,24,32,48,64,96};
constexpr int LastSize=int(std::size(IconSizes))-1;
constexpr int WidgetGap=16, AlignDistance=12, SpacingDistance=32, FineMove=5;
constexpr int MinWidth=324, MinHeight=216;
constexpr int NoteMinWidth=170, NoteMinHeight=130, NoteSize=264, NoteLimit=10000;
constexpr int PhotoMinSize=140, PhotoSize=300;
constexpr wchar_t PhotoTypes[]=L"*.jpg;*.jpeg;*.jfif;*.png;*.bmp;*.gif;*.tif;*.tiff;*.webp;*.heic;*.heif;*.avif;*.ico";
constexpr wchar_t ClassName[]=L"WinFolderView.Main.1";
constexpr wchar_t AppName[]=L"WinFolderView";
constexpr int AppIcon=1; // in app.rc
HICON appIcon(int size) {
    return static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(AppIcon),IMAGE_ICON,size,size,0));
}
enum Command { Choose=101, Explorer, Refresh, Grid, List, Desktop, Floating, Top, Quit, 
               Open, Reveal, Copy, Up, Menu, Views, Back, AddWidget, RemoveWidget,
               Pin, Rename, Settings, AddNote, AddPhoto, Tilted,
               PinPosition, PinSize, LockEditing, PinAll, SelectAll, SizeMenu=200, ThemeMenu=300,
               ThemeLook=400, TransparencyMenu, BlurOff=500, BlurOn, NoteColorMenu=600,
               SortMenu=700, SortUp=710, SortDown, ColumnMenu=720, ShowSizes=730, GoHome };
enum SortKey { ByName, ByDate, BySize, ByType, SortKeyCount };
struct Entry {
    wstring name;
    bool dir=false;
    ULONGLONG size=0,time=0; // the time is a FILETIME in UTC
    int rank=0;              // place in the order by name
    bool sized=false;        // a folder's size is found later
};
struct Result {
    vector<Entry> files;
    DWORD error=0;
    bool watching=false;
    unsigned generation=0;
};
wstring join(const wstring& root, const wstring& name) {
    return root + (root.empty() || root.back()==L'\\' ? L"" : L"\\") + name;
}
wstring parent(const wstring& path) {
    if (path.empty() || PathIsRootW(path.c_str())) return path;
    auto pos=path.find_last_of(L'\\');
    if(pos==wstring::npos) return path;
    return path.substr(0, pos==2 && path[1]==L':' ? 3 : pos);
}
wstring title(const wstring& path) {
    auto p=path.find_last_of(L'\\');
    return p==wstring::npos || p+1==path.size()?path:path.substr(p+1);
}
// Folders stay first in every order, and equal items follow their names.
void sortEntries(vector<Entry>& files,int key,bool down) {
    std::sort(files.begin(),files.end(),[=](const Entry& a,const Entry& b) {
        if(a.dir!=b.dir) return a.dir;
        int order=0;
        if(key==ByName) order=a.rank<b.rank?-1:a.rank>b.rank;
        else if(key==ByDate) order=a.time<b.time?-1:a.time>b.time;
        else if(key==BySize) order=a.size<b.size?-1:a.size>b.size;
        else if(!a.dir) order=StrCmpIW(PathFindExtensionW(a.name.c_str()),PathFindExtensionW(b.name.c_str()));
        if(order) return down?order>0:order<0;
        return a.rank<b.rank;
    });
}
// The date and time in the user's Windows format.
wstring dateText(ULONGLONG time,bool withTime) {
    const FILETIME file{DWORD(time),DWORD(time>>32)};
    SYSTEMTIME utc{},local{};
    if(!time || !FileTimeToSystemTime(&file,&utc) || !SystemTimeToTzSpecificLocalTime(nullptr,&utc,&local)) return L"";
    wchar_t text[96]{};
    if(!GetDateFormatEx(LOCALE_NAME_USER_DEFAULT,DATE_SHORTDATE,&local,nullptr,text,96,nullptr)) return L"";
    wstring result=text;
    if(withTime && GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT,TIME_NOSECONDS,&local,nullptr,text,96)) result+=wstring(L" ")+text;
    return result;
}
// Like File Explorer, leave out the extension of shortcuts.
wstring shownName(const Entry& f) {
    const wchar_t* ext=PathFindExtensionW(f.name.c_str());
    if(f.dir || ext==f.name.c_str() || (_wcsicmp(ext,L".lnk") && _wcsicmp(ext,L".url"))) return f.name;
    return f.name.substr(0,ext-f.name.c_str());
}
wstring sizeText(ULONGLONG size) {
    wchar_t text[48]{};
    return StrFormatByteSizeW(LONGLONG(size),text,48)?text:L"";
}
#include "foldersize.h"
// Settings files hold one line per value.
wstring escapeLines(const wstring& value) {
    wstring result;
    for(wchar_t c:value) {
        if(c==L'\\') result+=L"\\\\";
        else if(c==L'\n') result+=L"\\n";
        else if(c!=L'\r') result+=c;
    }
    return result;
}
wstring unescapeLines(const wstring& value) {
    wstring result;
    for(size_t i=0;i<value.size();++i) {
        if(value[i]!=L'\\' || i+1==value.size()) result+=value[i];
        else if(value[++i]==L'n') result+=L"\r\n";
        else result+=value[i];
    }
    return result;
}
wstring known(REFKNOWNFOLDERID id) {
    PWSTR p=nullptr;
    if(FAILED(SHGetKnownFolderPath(id,KF_FLAG_DONT_VERIFY,nullptr,&p))) return {};
    wstring s(p); CoTaskMemFree(p); return s;
}

// The desktop list belongs to Explorer. Hide only its window, leaving the
// user's desktop settings and files intact.
HWND desktopIcons() {
    HWND shell=GetShellWindow();
    HWND desktop=shell?FindWindowExW(shell,nullptr,L"SHELLDLL_DefView",nullptr):nullptr;
    if(desktop) return FindWindowExW(desktop,nullptr,L"SysListView32",nullptr);
    HWND icons=nullptr;
    EnumWindows([](HWND window,LPARAM result)->BOOL {
        wchar_t type[32]{};
        GetClassNameW(window,type,32);
        if(wcscmp(type,L"Progman") && wcscmp(type,L"WorkerW")) return TRUE;
        HWND view=FindWindowExW(window,nullptr,L"SHELLDLL_DefView",nullptr);
        HWND list=view?FindWindowExW(view,nullptr,L"SysListView32",nullptr):nullptr;
        if(!list) return TRUE;
        *reinterpret_cast<HWND*>(result)=list;
        return FALSE;
    },reinterpret_cast<LPARAM>(&icons));
    return icons;
}

// A separate process also restores the icon window when the panel crashes.
HANDLE guardStopEvent(DWORD ownerPid) {
    return CreateEventW(nullptr,TRUE,FALSE,(L"Local\\WinFolderView.GuardStop."+std::to_wstring(ownerPid)).c_str());
}
int guardDesktopIcons(DWORD ownerPid) {
    HANDLE owner=OpenProcess(SYNCHRONIZE,FALSE,ownerPid);
    if(!owner) return 1;
    HANDLE mutex=CreateMutexW(nullptr,FALSE,L"Local\\WinFolderView.DesktopIcons");
    if(!mutex) {CloseHandle(owner);return 1;}
    // The owner exits, or the user turns this setting off.
    HANDLE stop=guardStopEvent(ownerPid);
    if(!stop) {CloseHandle(mutex);CloseHandle(owner);return 1;}
    HANDLE handles[]={owner,mutex,stop},ends[]={owner,stop};
    DWORD lock=WaitForMultipleObjects(3,handles,FALSE,INFINITE);
    if(lock==WAIT_OBJECT_0+1 || lock==WAIT_ABANDONED_0+1) {
        HWND hidden=nullptr;
        DWORD hiddenPid=0;
        while(WaitForMultipleObjects(2,ends,FALSE,0)==WAIT_TIMEOUT) {
            HWND list=desktopIcons();
            DWORD pid=0;
            if(list) GetWindowThreadProcessId(list,&pid);
            if(list!=hidden || pid!=hiddenPid) {
                DWORD previousPid=0;
                if(hidden && GetWindowThreadProcessId(hidden,&previousPid) && previousPid==hiddenPid)
                    ShowWindowAsync(hidden,SW_SHOWNA);
                hidden=nullptr;
            }
            if(list && (GetWindowLongPtrW(list,GWL_STYLE)&WS_VISIBLE)) {
                if(ShowWindowAsync(list,SW_HIDE)) {hidden=list;hiddenPid=pid;}
            }
            if(WaitForMultipleObjects(2,ends,FALSE,500)!=WAIT_TIMEOUT) break;
        }
        DWORD pid=0;
        if(hidden && GetWindowThreadProcessId(hidden,&pid) && pid==hiddenPid)
            ShowWindowAsync(hidden,SW_SHOWNA);
        ReleaseMutex(mutex);
    }
    CloseHandle(stop);CloseHandle(mutex);CloseHandle(owner);
    return 0;
}

bool startDesktopGuard() {
    wchar_t exe[32768]{};
    DWORD size=GetModuleFileNameW(nullptr,exe,32768);
    if(!size || size>=32768) return false;
    wstring cmd=L"\""+wstring(exe)+L"\" --desktop-icons-guard "+std::to_wstring(GetCurrentProcessId());
    STARTUPINFOW startup{sizeof startup};
    PROCESS_INFORMATION process{};
    if(!CreateProcessW(exe,cmd.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&startup,&process))
        return false;
    CloseHandle(process.hThread);CloseHandle(process.hProcess);
    return true;
}

// A single pending result replaces obsolete snapshots. No polling while idle.
class Directory {
    HWND hwnd{};
    HANDLE wake=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    HANDLE stop=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    std::thread thread;
    std::mutex lock;
    wstring requested;
    unsigned serial=0;
    std::unique_ptr<Result> ready;
    void run() {
        HANDLE watch=INVALID_HANDLE_VALUE;
        HANDLE signals[]={stop,wake,nullptr};
        wstring path;
        unsigned seq=0;
        DWORD delay=INFINITE;
        for(;;) {
            signals[2]=watch;
            DWORD ev=WaitForMultipleObjects(watch==INVALID_HANDLE_VALUE?2:3,signals,FALSE,delay);
            if(ev==WAIT_OBJECT_0 || ev==WAIT_FAILED) break;
            if(ev==WAIT_OBJECT_0+1) {
                {
                    std::lock_guard<std::mutex> guard(lock);
                    path=requested; seq=serial;
                }
                if(watch!=INVALID_HANDLE_VALUE) FindCloseChangeNotification(watch);
                watch=FindFirstChangeNotificationW(path.c_str(),FALSE,
                    FILE_NOTIFY_CHANGE_FILE_NAME|FILE_NOTIFY_CHANGE_DIR_NAME|FILE_NOTIFY_CHANGE_ATTRIBUTES|
                    FILE_NOTIFY_CHANGE_SIZE|FILE_NOTIFY_CHANGE_LAST_WRITE);
            } else if(ev==WAIT_OBJECT_0+2) {
                if(!FindNextChangeNotification(watch)) {
                    FindCloseChangeNotification(watch); watch=INVALID_HANDLE_VALUE;
                } else if(delay==INFINITE) {
                    deadline=GetTickCount64()+135; delay=135; continue;
                } else {
                    // Coalesce bursts and still refresh during sustained updates.
                    ULONGLONG now=GetTickCount64();
                    if(now<deadline) {delay=DWORD(deadline-now); continue;}
                }
            }
            delay=INFINITE;
            auto out=std::make_unique<Result>();
            out->generation=seq; out->watching=watch!=INVALID_HANDLE_VALUE;
            WIN32_FIND_DATAW data{};
            HANDLE find=FindFirstFileExW(join(path,L"*").c_str(),FindExInfoBasic,&data,
                                         FindExSearchNameMatch,nullptr,FIND_FIRST_EX_LARGE_FETCH);
            if(find==INVALID_HANDLE_VALUE) {
                DWORD err=GetLastError();
                if(err!=ERROR_FILE_NOT_FOUND) out->error=err;
            } else {
                unsigned count=0;
                bool cancelled=false;
                do {
                    if((++count&255)==0) {
                        if(WaitForSingleObject(stop,0)==WAIT_OBJECT_0) {cancelled=true;break;}
                        std::lock_guard<std::mutex> guard(lock);
                        if(seq!=serial) {cancelled=true;break;}
                    }
                    if(data.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN|FILE_ATTRIBUTE_SYSTEM)) continue;
                    if(!wcscmp(data.cFileName,L".")||!wcscmp(data.cFileName,L"..")) continue;
                    bool dir=(data.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)!=0;
                    out->files.push_back({data.cFileName,dir,
                        ULONGLONG(data.nFileSizeHigh)<<32|data.nFileSizeLow,
                        ULONGLONG(data.ftLastWriteTime.dwHighDateTime)<<32|data.ftLastWriteTime.dwLowDateTime});
                } while(FindNextFileW(find,&data));
                DWORD err=GetLastError();
                FindClose(find);
                if(cancelled) continue;
                if(err!=ERROR_NO_MORE_FILES) out->error=err;
            }
            std::sort(out->files.begin(),out->files.end(),[](const Entry& a,const Entry& b){
                if(a.dir!=b.dir) return a.dir;
                return StrCmpLogicalW(a.name.c_str(),b.name.c_str())<0;
            });
            for(size_t i=0;i<out->files.size();++i) out->files[i].rank=int(i);
            {
                std::lock_guard<std::mutex> guard(lock);
                if(seq!=serial) continue;
                ready=std::move(out);
            }
            PostMessageW(hwnd,Updated,0,0);
        }
        if(watch!=INVALID_HANDLE_VALUE) FindCloseChangeNotification(watch);
    }
    ULONGLONG deadline=0;
public:
    void start(HWND h) {
        hwnd=h;thread=std::thread([this]{run();});
    }
    void request(const wstring& path) {
        std::lock_guard<std::mutex> guard(lock);
        requested=path; ++serial; ready.reset(); SetEvent(wake);
    }
    std::unique_ptr<Result> take() {
        std::lock_guard<std::mutex> guard(lock);
        return std::move(ready);
    }
    ~Directory() {
        SetEvent(stop);
        if(thread.joinable()) {CancelSynchronousIo(thread.native_handle());thread.join();}
        CloseHandle(stop);CloseHandle(wake);
    }
};

// Only visible items request icons. Share the system image list, never extract thumbnails.
struct IconRequest {wstring key,path; bool folder;};
class IconCache {
    HANDLE wake=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    std::mutex lock;
    bool stopping=false;
    std::thread thread;
    vector<IconRequest> pending;
    std::unordered_map<wstring,int> loaded;
    HIMAGELIST large{},miniSize{};
    IImageList* extraLarge=nullptr;
    std::unordered_map<wstring,vector<DWORD>> pictures; // used by the window's thread only
    // Draws on black and on white. The difference gives every pixel's alpha,
    // also for old icons that only have a mask.
    template<class Draw>
    static vector<DWORD> picture(int size,Draw draw) {
        const size_t count=size_t(size)*size;
        vector<DWORD> result;
        BITMAPINFO info{};
        auto& header=info.bmiHeader;
        header.biSize=sizeof header;header.biWidth=size;header.biHeight=-size;
        header.biPlanes=1;header.biBitCount=32;
        void* bits=nullptr;
        HDC dc=CreateCompatibleDC(nullptr);
        HBITMAP bitmap=dc?CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0):nullptr;
        if(bitmap) {
            auto old=SelectObject(dc,bitmap);
            auto pixels=static_cast<DWORD*>(bits);
            draw(dc);GdiFlush();
            result.assign(pixels,pixels+count);
            std::fill(pixels,pixels+count,0xffffffff);
            draw(dc);GdiFlush();
            for(size_t i=0;i<count;++i) {
                const int black=int((result[i]>>8)&255),white=int((pixels[i]>>8)&255);
                const int alpha=std::clamp(255-(white-black),0,255);
                DWORD value=DWORD(alpha)<<24;
                for(int shift:{0,8,16}) value|=std::min(DWORD(alpha),(result[i]>>shift)&255)<<shift;
                result[i]=value;
            }
            SelectObject(dc,old);DeleteObject(bitmap);
        }
        if(dc) DeleteDC(dc);
        return result;
    }
    void run(HWND hwnd) {
        HRESULT hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        while(WaitForSingleObject(wake,INFINITE)==WAIT_OBJECT_0) {
            vector<IconRequest> batch;
            {
                std::lock_guard<std::mutex> guard(lock);
                if(stopping) break;
                batch.swap(pending);
            }
            int changed=0;
            // Concurrent first requests from multiple widgets can return an
            // empty shell image list. Initialize it once on a worker thread.
            static std::once_flag initialized;
            std::call_once(initialized,[] {
                SHFILEINFOW folder{};
                SHGetFileInfoW(L"folder",FILE_ATTRIBUTE_DIRECTORY,&folder,sizeof folder,
                               SHGFI_SYSICONINDEX|SHGFI_USEFILEATTRIBUTES);
            });
            for(auto &i:batch) {
                {
                    std::lock_guard<std::mutex> guard(lock);
                    if(stopping) break;
                    if(loaded.count(i.key)) continue;
                }
                SHFILEINFOW info{};
                UINT flags=SHGFI_SYSICONINDEX|SHGFI_LARGEICON;
                if(i.key[0]!=L'@') flags|=SHGFI_USEFILEATTRIBUTES;
                DWORD attr=i.folder?FILE_ATTRIBUTE_DIRECTORY:FILE_ATTRIBUTE_NORMAL;
                auto big=(HIMAGELIST)SHGetFileInfoW(i.path.c_str(),attr,&info,sizeof info,flags);
                int index=big?info.iIcon:-1;
                auto mini=(HIMAGELIST)SHGetFileInfoW(i.path.c_str(),attr,&info,sizeof info,flags|SHGFI_SMALLICON);
                {
                    std::lock_guard<std::mutex> guard(lock);
                    if(loaded.size()>=2048) loaded.clear();
                    loaded.emplace(i.key,index);
                    if(big) large=big;
                    if(mini) miniSize=mini;
                }
                if(++changed%16==0) PostMessageW(hwnd,Icons,0,0);
            }
            if(changed%16) PostMessageW(hwnd,Icons,0,0);
        }
        if(SUCCEEDED(hr)) CoUninitialize();
    }
public:
    void start(HWND h) {thread=std::thread([this,h]{run(h);});}
    void draw(HDC dc,ThemeSurface& surface,int x,int y,int size,const wstring& base,const Entry& item) {
        wstring ext=PathFindExtensionW(item.name.c_str());
        if(!ext.empty()) CharLowerBuffW(ext.data(),DWORD(ext.size()));
        bool special=!item.dir && (ext==L".exe"||ext==L".lnk"||ext==L".ico");
        wstring key=item.dir?L"folder":special?L"@"+join(base,item.name):L"file"+ext;
        int index;
        HIMAGELIST list;
        {
            std::lock_guard<std::mutex> guard(lock);
            auto it=loaded.find(key);
            if(it==loaded.end()) {
                if(pending.size()<512 && std::none_of(pending.begin(),pending.end(),
                   [&](const IconRequest& r){return r.key==key;})) {
                    pending.push_back({key,special?key.substr(1):L"item"+ext,item.dir});
                    SetEvent(wake);
                }
                return;
            }
            index=it->second; list=size<=16?miniSize:large;
        }
        if(!list || index<0) return;
        const wstring name=std::to_wstring(size)+key;
        auto found=pictures.find(name);
        if(found==pictures.end()) {
            if(pictures.size()>=512) pictures.clear();
            found=pictures.emplace(name,picture(size,[&](HDC target) {drawIcon(target,0,0,size,list,index);})).first;
        }
        if(!surface.image(dc,x,y,size,found->second)) drawIcon(dc,x,y,size,list,index);
    }
    void drawIcon(HDC dc,int x,int y,int size,HIMAGELIST list,int index) {
        int cx=0,cy=0;
        ImageList_GetIconSize(list,&cx,&cy);
        if(size==cx && size==cy) {
            ImageList_Draw(list,index,dc,x,y,ILD_TRANSPARENT);
            return;
        }
        HICON icon=nullptr;
        if(size>cx) {
            if(!extraLarge) SHGetImageList(SHIL_EXTRALARGE,IID_PPV_ARGS(&extraLarge));
            if(extraLarge) extraLarge->GetIcon(index,ILD_TRANSPARENT,&icon);
        }
        if(!icon) icon=ImageList_GetIcon(list,index,ILD_TRANSPARENT);
        if(icon) {
            DrawIconEx(dc,x,y,icon,size,size,0,nullptr,DI_NORMAL);
            DestroyIcon(icon);
        }
    }
    ~IconCache() {
        if(extraLarge) extraLarge->Release();
        {std::lock_guard<std::mutex> guard(lock);stopping=true;}
        SetEvent(wake);
        if(thread.joinable()) thread.join();
        CloseHandle(wake);
    }
};

void fill(HDC dc,RECT r,COLORREF color) {
    SetDCBrushColor(dc,color);FillRect(dc,&r,(HBRUSH)GetStockObject(DC_BRUSH));
}
void roundBox(HDC dc,RECT r,COLORREF color,int radius) {
    HGDIOBJ pen=SelectObject(dc,GetStockObject(NULL_PEN));
    HGDIOBJ brush=SelectObject(dc,GetStockObject(DC_BRUSH));
    SetDCBrushColor(dc,color);RoundRect(dc,r.left,r.top,r.right+1,r.bottom+1,radius,radius);
    SelectObject(dc,pen);SelectObject(dc,brush);
}
void label(HDC dc,HFONT font,const wstring& value,RECT r,COLORREF color,UINT fmt=DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS) {
    HGDIOBJ old=SelectObject(dc,font);SetTextColor(dc,color);
    DrawTextW(dc,value.c_str(),int(value.size()),&r,fmt|DT_NOPREFIX);
    SelectObject(dc,old);
}
struct Span { LONG start,end; };

// Work in screen coordinates. A move shifts both ends, while a resize
// adjusts only the edge being dragged. Pick the nearest match on each axis.
struct SnapAxis {
    LONG start,end;
    bool moveStart,moveEnd;
    int minimum,threshold;
    LONG offset=0;
    void consider(LONG delta) {
        if(std::abs(delta)>threshold) return;
        if(end-start+(moveEnd?delta:0)-(moveStart?delta:0)<minimum) return;
        offset=delta;
        threshold=int(std::abs(delta))-1;
    }
    void align(LONG low,LONG high,int gap,bool screen) {
        if(moveStart) {
            consider(low-start);
            consider((screen?low:high)+gap-start);
        }
        if(moveEnd) {
            consider(high-end);
            consider((screen?high:low)-gap-end);
        }
        if(moveStart && moveEnd) consider(low+(high-low-(end-start))/2-start);
    }
    // Only widgets in the same row or column participate in spacing.
    bool space(const vector<Span>& neighbors,Span work,int gap,int reach) {
        const Span *before=nullptr,*after=nullptr;
        for(const auto& item:neighbors) {
            if(item.end<=start+reach-gap && (!before || item.end>before->end)) before=&item;
            if(item.start>=end-reach+gap && (!after || item.start<after->start)) after=&item;
        }
        if(!before && !after) return false;
        LONG size=end-start;
        LONG low=before?before->end:work.start;
        LONG high=after?after->start:work.end;
        auto fit=[&](LONG target) {
            if(target<low || target+size>high || std::abs(target-start)>reach) return false;
            offset=target-start;
            return true;
        };
        // Between two neighbors, split the available space equally.
        if(before && after && high-low>size && fit(low+(high-low-size)/2)) return true;

        // At the end of a row, repeat the preceding gap if it is nearby.
        bool fromLeft=before && (!after || start-low<=high-end);
        LONG reference=LONG_MAX;
        for(const auto& item:neighbors) {
            LONG separation=fromLeft?before->start-item.end:item.start-after->end;
            if(separation>0) reference=std::min(reference,separation);
        }
        if(reference!=LONG_MAX && fit(fromLeft?low+reference:high-reference-size)) return true;
        return fit(fromLeft?low+gap:high-gap-size);
    }
    void apply(LONG& low,LONG& high) const {
        if(moveStart) low+=offset;
        if(moveEnd) high+=offset;
    }
};

// One shell object (menu or drag data) for files that share a folder. Files
// that have disappeared in the meantime are left out.
template<class T>
Microsoft::WRL::ComPtr<T> shellItemObject(HWND window,const vector<wstring>& paths) {
    Microsoft::WRL::ComPtr<T> result;
    Microsoft::WRL::ComPtr<IShellFolder> folder;
    vector<PIDLIST_ABSOLUTE> ids;
    vector<PCUITEMID_CHILD> items;
    for(const auto& path:paths) {
        PIDLIST_ABSOLUTE id=nullptr;
        if(SUCCEEDED(SHParseDisplayName(path.c_str(),nullptr,&id,0,nullptr))) ids.push_back(id);
    }
    for(auto id:ids) items.push_back(ILFindLastID(id));
    if(!ids.empty() && SUCCEEDED(SHBindToParent(ids[0],IID_PPV_ARGS(&folder),nullptr)))
        folder->GetUIObjectOf(window,UINT(items.size()),items.data(),__uuidof(T),nullptr,
                              reinterpret_cast<void**>(result.GetAddressOf()));
    for(auto id:ids) CoTaskMemFree(id);
    return result;
}

// Explorer supplies the verbs, submenus and custom-drawn items for these files.
class ShellMenu {
    Microsoft::WRL::ComPtr<IContextMenu> context;
    Microsoft::WRL::ComPtr<IContextMenu2> menu2;
    Microsoft::WRL::ComPtr<IContextMenu3> menu3;
    HMENU menu=CreatePopupMenu();
    static constexpr UINT first=1;
public:
    ShellMenu()=default;
    ShellMenu(const ShellMenu&)=delete;
    ShellMenu& operator=(const ShellMenu&)=delete;
    ~ShellMenu() {if(menu) DestroyMenu(menu);}

    bool populate(HWND window,const vector<wstring>& targets) {
        if(!menu) return false;
        context=shellItemObject<IContextMenu>(window,targets);
        if(!context) return false;
        if(FAILED(context.As(&menu3))) context.As(&menu2);
        UINT flags=CMF_NORMAL;
        if(GetKeyState(VK_SHIFT)&0x8000) flags|=CMF_EXTENDEDVERBS;
        return SUCCEEDED(context->QueryContextMenu(menu,0,first,0x7fff,flags)) && GetMenuItemCount(menu)>0;
    }
    bool handle(UINT msg,WPARAM wp,LPARAM lp,LRESULT& result) {
        if(msg!=WM_INITMENUPOPUP && msg!=WM_DRAWITEM && msg!=WM_MEASUREITEM && msg!=WM_MENUCHAR)
            return false;
        if(menu3) return menu3->HandleMenuMsg2(msg,wp,lp,&result)==S_OK;
        if(!menu2 || msg==WM_MENUCHAR) return false;
        result=msg==WM_INITMENUPOPUP?0:TRUE;
        return menu2->HandleMenuMsg(msg,wp,lp)==S_OK;
    }
    void show(HWND window,const vector<wstring>& targets,POINT pt) {
        SetForegroundWindow(window);
        if(!populate(window,targets)) {
            notify(window,Text::MenuFailed,AppName);
            return;
        }
        UINT id=TrackPopupMenuEx(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,pt.x,pt.y,window,nullptr);
        PostMessageW(window,WM_NULL,0,0);
        if(!id) return;
        wstring directory=parent(targets.front());
        CMINVOKECOMMANDINFOEX command{sizeof command};
        command.hwnd=window;
        command.fMask=CMIC_MASK_UNICODE|CMIC_MASK_PTINVOKE;
        if(GetKeyState(VK_SHIFT)&0x8000) command.fMask|=CMIC_MASK_SHIFT_DOWN;
        if(GetKeyState(VK_CONTROL)&0x8000) command.fMask|=CMIC_MASK_CONTROL_DOWN;
        command.lpVerb=MAKEINTRESOURCEA(id-first);
        command.lpVerbW=MAKEINTRESOURCEW(id-first);
        command.lpDirectoryW=directory.c_str();
        command.nShow=SW_SHOWNORMAL;
        command.ptInvoke=pt;
        HRESULT hr=context->InvokeCommand(reinterpret_cast<CMINVOKECOMMANDINFO*>(&command));
        if(FAILED(hr) && hr!=HRESULT_FROM_WIN32(ERROR_CANCELLED) && hr!=E_ABORT)
            notify(window,Text::ActionFailed,AppName);
    }
};

const wchar_t* themeName(Theme theme) {
    return theme==Classic?tr(Text::Classic):theme==Mica?tr(Text::Mica):
           theme==Acrylic?tr(Text::Acrylic):palettes[theme].name;
}

enum class Kind {Folder,Note,Photo};
class PanelDropTarget;
struct Panel;
struct SettingsWindow;
struct Monitor {
    wstring id;
    RECT area{},work{};
    bool primary=false;
};
struct Board {
    vector<std::unique_ptr<Panel>> widgets,retired;
    // Copies of the main monitor's widgets on the other monitors.
    vector<std::unique_ptr<Panel>> mirrors;
    vector<Monitor> testMonitors;
    bool mirror=false,syncing=false;
    bool settling=false; // the monitors have changed, but not yet the widgets
    vector<Monitor> monitors() const;
    Monitor mainMonitor(const vector<Monitor>& list) const;
    vector<Panel*> all() const;
    void dropMirrors(const Panel* original=nullptr);
    void updateMirrors();
    void arrangeMirrors();
    void syncFrom(Panel* changed);
    void moved(Panel* panel);
    void monitorsChanged();
    void setMirror(bool on);
    wstring ini;
    bool temporary=false,hidden=false;
    // General settings, shared by every widget.
    wstring language;
    bool hideIcons=true,hoverLists=true,snapping=true;
    bool listSizes=true,gridSizes=false; // for new widgets
    bool allShowSizes(bool list) const;
    void showSizes(bool list,bool on);
    std::unique_ptr<SettingsWindow> settings;
    HANDLE guardStop=nullptr;
    HWINEVENTHOOK orderHook=nullptr;
    static inline HWND eventTarget=nullptr;
    static void CALLBACK onReorder(HWINEVENTHOOK,DWORD,HWND window,LONG object,LONG,DWORD,DWORD) {
        if(window==GetDesktopWindow() && object==OBJID_CLIENT && eventTarget)
            PostMessageW(eventTarget,DesktopOrderChanged,0,0);
    }
    void attachPrimary();
    bool create(const wstring& folder,bool restore=false,HWND source=nullptr,Kind kind=Kind::Folder);
    bool createNote(HWND source);
    void remove(Panel* panel);
    void saveLayout();
    void checkDesktop();
    bool allPinned() const;
    void openSettings(HWND source);
    void loadGeneral();
    void saveGeneral();
    void setLanguage(const wstring& code);
    bool applyDesktopIcons() {
        if(!guardStop) guardStop=guardStopEvent(GetCurrentProcessId());
        if(!guardStop) return !hideIcons;
        if(!hideIcons) return SetEvent(guardStop)!=FALSE;
        ResetEvent(guardStop);
        return startDesktopGuard();
    }
    int run(HINSTANCE instance,int show,int argc,LPWSTR* argv);
};

struct Panel {
    HWND h{};
    // The position relative to a monitor, which may be disconnected.
    struct Place {wstring monitor;int x=0,y=0,w=0,h=0,dpi=96;};
    Place place;
    bool displaced=false; // not at that position for now
    bool parked=false;    // hidden while the main monitor is mirrored
    Panel* original=nullptr; // set in copies
    wstring mirrorOn;
    void moveTo(const RECT& r);
    void rememberPlace(const RECT& r);
    void loadPlace();
    void restorePlace();
    void copyFields(const Panel& from);
    void copyFrom(const Panel& from);
    Theme theme=Mica;
    // A sticky note shows its own text instead of a folder.
    bool note=false;
    int noteColor=0,noteHeight=0;
    wstring noteText;
    HWND noteEdit=nullptr;
    HFONT noteFont{};
    RECT noteBox() const {return {u(16),top(),width-u(16),bottom()};}
    bool onNote(POINT p) const {
        return note && !locked(LockEdit) && p.y>=top() && p.y<bottom() && !(limit() && p.x>=width-u(14));
    }
    int minWidth() const {return photo?PhotoMinSize:note?NoteMinWidth:MinWidth;}
    int minHeight() const {return photo?PhotoMinSize:note?NoteMinHeight:MinHeight;}
    // A photo keeps its file's location in "path" and its caption as the title.
    bool photo=false,photoBusy=false,fitPhoto=false;
    int photoTilt=-20; // tenths of a degree
    UINT photoSerial=0;
    std::shared_ptr<PhotoImage> photoImage;
    bool folder() const {return !note && !photo;}
    PhotoLayout photoLayout() const {return PhotoLayout(width,height,dpi,photoTilt);}
    // An empty custom title follows the current folder's name.
    wstring customTitle;
    HWND titleEdit=nullptr;
    wstring heading() const {return customTitle.empty() && !photo?note?wstring(tr(Text::Note)):title(path):customTitle;}
    RECT titleBox() const {
        if(photo) return photoLayout().caption;
        return {u(16),u(note?5:11),action(note?Menu:away()?GoHome:Views).left-u(6),u(note?37:43)};
    }
    // Only the words are clickable. The rest of the header moves the widget.
    bool onTitle(POINT p) const {
        RECT r=titleBox();
        if(owner || locked(LockEdit) || !PtInRect(&r,p)) return false;
        if(photo) return true;
        HDC dc=GetDC(h);
        auto old=SelectObject(dc,bold);
        SIZE size{};
        wstring name=heading();
        GetTextExtentPoint32W(dc,name.c_str(),int(name.size()),&size);
        SelectObject(dc,old);ReleaseDC(h,dc);
        return p.x<r.left+size.cx+u(4);
    }
    bool freeMove() const {return !board || !board->snapping || (GetKeyState(VK_SHIFT)&0x8000);}
    bool titlePress=false;
    POINT pressPoint{};
    ThemeSurface surface;
    int transparency=ThemeDefault;
    bool blur=true,layeredText=false;
    void applySurface() {
        if(photo) {preparePhotoWindow(h);return;}
        surface.apply(h,theme,transparency,blur,colors());
    }
    void inheritLook(const Panel& other) {
        if(note!=other.note || photo!=other.photo) return;
        noteColor=other.noteColor;
        theme=other.theme;transparency=other.transparency;blur=other.blur;
        sortKey=other.sortKey;sortDown=other.sortDown;
        listSizes=other.listSizes;gridSizes=other.gridSizes;
    }
    int sortKey=ByName;
    bool sortDown=false;
    void sortBy(int key,bool down) {
        sortKey=key;sortDown=down;
        auto next=model;
        sortEntries(next.files,sortKey,sortDown);
        show(std::move(next));
        setScroll(0);
    }
    bool listSizes=true,gridSizes=false;
    bool showsSizes() const {return folder() && !owner && (compact?listSizes:gridSizes);}
    void setSizes(bool list,bool on) {
        (list?listSizes:gridSizes)=on;
        requestSizes();
        setScroll(scroll);
        save();
    }
    // Changes deep inside a folder are not reported, so sizes also get old.
    struct Measured {ULONGLONG size=0,time=0,when=0;bool stale=false;};
    std::unordered_map<wstring,Measured> measured;
    FolderSizes sizer;
    void fillSizes(vector<Entry>& files) const {
        for(auto& f:files) if(f.dir) {
            const auto found=measured.find(join(path,f.name));
            f.sized=found!=measured.end();
            f.size=f.sized && found->second.size!=SizeUnavailable?found->second.size:0;
        }
    }
    wstring sizeLabel(const Entry& f) const {
        if(!f.dir) return sizeText(f.size);
        const auto found=measured.find(join(path,f.name));
        if(found==measured.end()) return L"…";
        return found->second.size==SizeUnavailable?L"":sizeText(found->second.size);
    }
    void requestSizes(bool aged=false) {
        KillTimer(h,SizeTimer);
        vector<FolderSizes::Item> wanted;
        if(showsSizes() || (folder() && !owner && sortKey==BySize)) {
            const ULONGLONG now=GetTickCount64();
            for(const auto& f:model.files) {
                if(!f.dir) break; // folders come first
                const wstring full=join(path,f.name);
                const auto found=measured.find(full);
                if(found!=measured.end()) {
                    auto& known=found->second;
                    const bool changed=known.time!=f.time;
                    if((changed && now-known.when>=SizeRetry) || (aged && now-known.when>=SizeAge)) known.stale=true;
                    // Do not keep measuring a folder that changes all the time.
                    if(changed && !known.stale) SetTimer(h,SizeTimer,SizeRetry,nullptr);
                    if(!known.stale) continue;
                }
                wanted.push_back({full,f.time,0});
            }
        }
        sizer.request(std::move(wanted));
    }
    void takeSizes() {
        if(measured.size()>10000) measured.clear();
        for(auto& item:sizer.take()) measured[item.path]={item.size,item.time,GetTickCount64(),false};
        fillSizes(model.files);
        paintAgain();
        if(!sizer.idle()) return;
        requestSizes();
        // Sort once at the end, so that items do not jump about meanwhile.
        if(sortKey!=BySize) return;
        auto next=model;
        sortEntries(next.files,sortKey,sortDown);
        if(std::equal(next.files.begin(),next.files.end(),model.files.begin(),
            [](const Entry& a,const Entry& b) {return a.rank==b.rank;})) return;
        show(std::move(next));
        setScroll(scroll);
    }
    // The list view shows the date and size beside the names. A narrow widget
    // leaves out the time first and then the date, to keep names readable.
    struct Columns {int date=0,size=0;bool time=false;};
    int dateWidth=0,shortDateWidth=0;
    bool detailed() const {return compact && !owner && folder();}
    Columns columns() const {
        const int room=cell()-u(32+iconSize()+18+90),size=listSizes?u(66):0;
        if(room>=dateWidth+size) return {dateWidth,size,true};
        if(room>=shortDateWidth+size) return {shortDateWidth,size,false};
        return {0,room>=size?size:0,false};
    }
    // Horizontal place of a column. Empty when it does not fit.
    RECT column(int key) const {
        const auto shown=columns();
        const int right=u(10)+cell()-u(8),y=u(57),end=u(79);
        if(key==BySize) return shown.size?RECT{right-shown.size,y,right,end}:RECT{};
        if(key==ByDate) return shown.date?RECT{right-shown.size-shown.date,y,right-shown.size,end}:RECT{};
        return {u(18),y,right-shown.size-shown.date,end};
    }
    int measure(HFONT font,const wstring& value) const {
        HDC dc=GetDC(h);
        auto old=SelectObject(dc,font);
        SIZE size{};
        GetTextExtentPoint32W(dc,value.c_str(),int(value.size()),&size);
        SelectObject(dc,old);ReleaseDC(h,dc);
        return size.cx;
    }
    void paintColumns(HDC dc) {
        const auto& c=colors();
        for(int key:{ByName,ByDate,BySize}) {
            RECT r=column(key);
            if(IsRectEmpty(&r)) continue;
            if(button==ColumnMenu+key) tile(dc,r,false);
            const wstring name=tr(key==ByName?Text::SortName:key==ByDate?Text::SortDate:Text::SortSize);
            const bool active=key==sortKey;
            const int arrow=active?u(14):0;
            if(key==ByName) r.left=u(42);
            else r.left=std::max(int(r.left),int(r.right)-measure(miniSize,name)-arrow-u(1));
            r.right-=arrow;
            label(dc,miniSize,name,r,active?c.accent:c.dim);
            if(!active) continue;
            const int x=std::min(int(r.right),int(r.left)+measure(miniSize,name)+u(2));
            label(dc,tickFont,sortDown?L"\xE70D":L"\xE70E",{x,r.top,x+u(12),r.bottom},c.accent,DT_CENTER|DT_SINGLELINE|DT_VCENTER);
        }
    }
    const Palette& colors() const {return photo?photoPalette:note?notePalettes[noteColor]:palettes[theme];}
    Directory directory;
    IconCache icons;
    Result model;
    Board* board=nullptr;
    wstring path,section=L"Panel";
    wstring home; // the folder this widget was made for
    bool away() const {return folder() && !owner && !home.empty() && _wcsicmp(home.c_str(),path.c_str())!=0;}
    vector<wstring> history;
    bool compact=false,busy=true,temporary=false,trayAdded=false,dragScroll=false,tracking=false;
    bool moving=false;
    // Files can be dragged out of and into the widget.
    PanelDropTarget* dropTarget=nullptr;
    bool itemPress=false,dragging=false,dropping=false;
    int dropItem=-1; // the subfolder under the pointer, or the whole widget
    void enableDrop();
    void disableDrop();
    void dragPicked();
    // "sel" is the item the keyboard moves from. "mark" is the fixed end of a
    // Shift selection.
    std::set<int> picked,bandBase;
    int mark=-1;
    bool pickOnRelease=false,toggleOnRelease=false,tickHover=false;
    bool banding=false;
    POINT bandStart{},bandEnd{}; // relative to the contents, not to the window
    POINT bandPointer{};
    void pickOnly(int index) {
        picked.clear();
        if(index>=0) picked.insert(index);
        sel=mark=index;
        paintAgain();
    }
    void togglePick(int index) {
        if(!picked.erase(index)) picked.insert(index);
        sel=mark=index;
        paintAgain();
    }
    void pickRange(int index,bool keep) {
        if(mark<0 || mark>=count()) mark=std::max(0,sel);
        if(!keep) picked.clear();
        for(int i=std::min(mark,index);i<=std::max(mark,index);++i) picked.insert(i);
        sel=index;
        paintAgain();
    }
    void pickAll() {
        for(int i=0;i<count();++i) picked.insert(i);
        if(sel<0 && count()) sel=mark=0;
        paintAgain();
    }
    vector<wstring> pickedPaths() const {
        vector<wstring> result;
        for(int i:picked) result.push_back(join(path,model.files[i].name));
        return result;
    }
    // The check box of an item adds it to the selection without the Ctrl key.
    RECT tick(int index) const {
        const RECT r=box(index);
        const int size=u(16),x=r.left+u(8),y=compact?(r.top+r.bottom-size)/2:r.top+u(7);
        return {x,y,x+size,y+size};
    }
    bool onTick(POINT p) const {
        const int index=owner || !folder()?-1:hit(p);
        if(index<0) return false;
        // The clickable area is larger than the box, and a full row high in lists.
        const RECT r=tick(index);
        return p.x<r.right+u(4) && (compact || p.y<r.bottom+u(4));
    }
    void paintTick(HDC dc,int index,bool chosen) {
        const auto& c=colors();
        RECT r=tick(index);
        if(theme==LiquidGlass) {
            // A round mark, as in Apple's lists.
            const bool lit=chosen || (index==hover && tickHover);
            surface.liquid(dc,r,u(8),lit?c.selection:c.text,chosen?1:0.85);
            if(chosen) ::label(dc,tickFont,L"\xE73E",r,RGB(255,255,255),DT_CENTER|DT_SINGLELINE|DT_VCENTER);
            else {
                InflateRect(&r,-std::max(1,u(1)),-std::max(1,u(1)));
                surface.liquid(dc,r,u(8),c.base,0.8);
            }
            return;
        }
        roundBox(dc,r,chosen || (index==hover && tickHover)?c.accent:c.dim,u(5));
        if(chosen) {
            ::label(dc,tickFont,L"\xE73E",r,c.base,DT_CENTER|DT_SINGLELINE|DT_VCENTER);
            return;
        }
        InflateRect(&r,-std::max(1,u(1)),-std::max(1,u(1)));
        roundBox(dc,r,c.base,u(4));
    }
    void pressItem(POINT p,bool ctrl,bool shift) {
        const int index=hit(p);
        ctrl=ctrl || onTick(p);
        pickOnRelease=toggleOnRelease=false;
        pressPoint=p;
        if(index<0) {
            // Empty space starts a selection rectangle.
            if(!ctrl && !shift) pickOnly(-1);
            bandBase=picked;
            bandStart=bandEnd={p.x,p.y+scroll};
            bandPointer=p;
            banding=true;
            SetTimer(h,BandTimer,40,nullptr);
        } else {
            // A pressed item may be the start of a drag of the whole selection,
            // so reducing the selection waits for the button's release.
            if(shift) pickRange(index,ctrl);
            else if(picked.count(index)) (ctrl?toggleOnRelease:pickOnRelease)=true;
            else if(ctrl) togglePick(index);
            else pickOnly(index);
            itemPress=true;
        }
        SetCapture(h);
    }
    void releaseItem() {
        const bool toggle=std::exchange(toggleOnRelease,false),only=std::exchange(pickOnRelease,false);
        itemPress=false;ReleaseCapture();
        const int index=hit(pressPoint);
        if(index<0 || !picked.count(index)) return;
        if(toggle) togglePick(index);
        else if(only) pickOnly(index);
    }
    RECT band() const {
        return {std::min(bandStart.x,bandEnd.x),std::min(bandStart.y,bandEnd.y)-scroll,
                std::max(bandStart.x,bandEnd.x)+1,std::max(bandStart.y,bandEnd.y)-scroll+1};
    }
    void moveBand(POINT p) {
        bandPointer=p;
        bandEnd={p.x,std::clamp(int(p.y),top(),bottom())+scroll};
        const RECT area=band();
        picked=bandBase;
        for(int i=0;i<count();++i) {
            RECT r=box(i),common{};
            InflateRect(&r,compact?0:-u(8),compact?0:-u(6));
            if(IntersectRect(&common,&r,&area)) {picked.insert(i);sel=mark=i;}
        }
        paintAgain();
    }
    void scrollBand() {
        const int step=bandPointer.y<top()?-1:bandPointer.y>=bottom()?1:0;
        if(!step || !limit()) return;
        setScroll(scroll+step*std::max(1,row()/4));
        moveBand(bandPointer);
    }
    void endBand() {
        if(!banding) return;
        banding=false;
        KillTimer(h,BandTimer);
        paintAgain();
    }
    void openPicked() {
        const auto targets=pickedPaths();
        if(targets.size()>OpenWithoutAsking && MessageBoxW(h,tr(Text::OpenMany,std::to_wstring(targets.size())).c_str(),AppName,
            MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION|(rightToLeft()?MB_RTLREADING|MB_RIGHT:0))!=IDYES) return;
        bool failed=false;
        for(const auto& target:targets)
            failed|=reinterpret_cast<INT_PTR>(ShellExecuteW(h,L"open",target.c_str(),nullptr,nullptr,SW_SHOWNORMAL))<=32;
        if(failed) notify(h,Text::OpenFailed,AppName);
    }
    void acceptDrop(const vector<wstring>& files,const wstring& text);
    enum Lock {LockMove=1,LockSize=2,LockEdit=4,LockPlace=LockMove|LockSize};
    int locks=0;
    bool locked(int parts) const {return (locks&parts)==parts;}
    int gridSize=2,listSize=0;
    Panel* owner=nullptr;
    std::unique_ptr<Panel> child;
    int expanded=-1;
    Entry pendingOpen{};
    vector<wstring> shellTargets;
    ShellMenu* activeMenu=nullptr;
    ULONGLONG leaveSince=0;
    RECT anchor{};
    bool opensLeft=false;
    RECT moveOrigin{};
    HWND preview{};
    int mode=Desktop, dpi=96, width=0,height=0,scroll=0,sel=-1,hover=-1,button=-1,grab=0;
    HFONT normal{},bold{},miniSize{},symbol{},tickFont{},sizeFont{};
    NOTIFYICONDATAW nid{};
    UINT taskbar=RegisterWindowMessageW(L"TaskbarCreated");
    int u(int n) const {return MulDiv(n,dpi,96);}
    void snap(RECT& proposed,WPARAM edge) const {
        bool move=edge==0;
        bool movedX=std::abs(proposed.left-moveOrigin.left)>u(FineMove);
        bool movedY=std::abs(proposed.top-moveOrigin.top)>u(FineMove);
        if(move && !movedX && !movedY) return;
        HMONITOR monitor=MonitorFromRect(&proposed,MONITOR_DEFAULTTONEAREST);
        MONITORINFO info{sizeof info};
        if(!GetMonitorInfoW(monitor,&info)) return;
        bool left=move || edge==WMSZ_LEFT || edge==WMSZ_TOPLEFT || edge==WMSZ_BOTTOMLEFT;
        bool right=move || edge==WMSZ_RIGHT || edge==WMSZ_TOPRIGHT || edge==WMSZ_BOTTOMRIGHT;
        bool upper=move || edge==WMSZ_TOP || edge==WMSZ_TOPLEFT || edge==WMSZ_TOPRIGHT;
        bool lower=move || edge==WMSZ_BOTTOM || edge==WMSZ_BOTTOMLEFT || edge==WMSZ_BOTTOMRIGHT;
        int distance=u(AlignDistance);
        SnapAxis x{proposed.left,proposed.right,left,right,u(minWidth()),distance};
        SnapAxis y{proposed.top,proposed.bottom,upper,lower,u(minHeight()),distance};
        int gap=u(WidgetGap);
        x.align(info.rcWork.left,info.rcWork.right,gap,true);
        y.align(info.rcWork.top,info.rcWork.bottom,gap,true);
        vector<Span> rowNeighbors,columnNeighbors;
        for(const Panel* other:board->all()) {
            if(other==this || IsIconic(other->h) || !IsWindowVisible(other->h)) continue;
            RECT r{},intersection{};
            if(!GetWindowRect(other->h,&r) || !IntersectRect(&intersection,&r,&info.rcMonitor)) continue;
            x.align(r.left,r.right,gap,false);
            y.align(r.top,r.bottom,gap,false);
            if(move && r.top<proposed.bottom && proposed.top<r.bottom)
                rowNeighbors.push_back({r.left,r.right});
            if(move && r.left<proposed.right && proposed.left<r.right)
                columnNeighbors.push_back({r.top,r.bottom});
        }
        auto work=info.rcWork;
        bool inRow=move && x.space(rowNeighbors,{work.left,work.right},gap,u(SpacingDistance));
        bool inColumn=move && y.space(columnNeighbors,{work.top,work.bottom},gap,u(SpacingDistance));
        if(!move || movedX || inRow || inColumn) x.apply(proposed.left,proposed.right);
        if(!move || movedY || inRow || inColumn) y.apply(proposed.top,proposed.bottom);
    }
    // Cache one premultiplied alpha surface for the duration of the drag.
    bool drawPreview(int w,int ht) {
        BITMAPINFO info{};
        auto& b=info.bmiHeader;
        b.biSize=sizeof b;b.biWidth=w;b.biHeight=-ht;b.biPlanes=1;b.biBitCount=32;
        HDC dc=CreateCompatibleDC(nullptr);
        if(!dc) return false;
        void* bits=nullptr;
        HBITMAP bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);
        if(!bitmap) {DeleteDC(dc);return false;}
        auto old=SelectObject(dc,bitmap);
        auto pixels=static_cast<DWORD*>(bits);
        int radius=u(16),stroke=u(2),glow=u(9);
        for(int y=0;y<ht;++y) {
            int dy=std::min(y,ht-1-y);
            for(int x=0;x<w;++x) {
                int dx=std::min(x,w-1-x);
                double depth=std::min(dx,dy)+0.5;
                if(dx<radius && dy<radius)
                    depth=radius-std::hypot(radius-dx-0.5,radius-dy-0.5);
                double rim=std::clamp(std::min(depth,stroke+1.0-depth),0.0,1.0);
                double fade=std::clamp(1.0-depth/glow,0.0,1.0);
                int alpha=depth<0?0:int(20+40*fade*fade+180*rim);
                COLORREF tint=colors().accent;
                int red=int(GetRValue(tint)+(255-GetRValue(tint))*rim*0.25);
                int green=int(GetGValue(tint)+(255-GetGValue(tint))*rim*0.25);
                int blue=int(GetBValue(tint)+(255-GetBValue(tint))*rim*0.25);
                *pixels++=(DWORD(alpha)<<24)|DWORD(red*alpha/255<<16)|
                          DWORD(green*alpha/255<<8)|DWORD(blue*alpha/255);
            }
        }
        BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};
        POINT origin{};SIZE size{w,ht};
        BOOL ok=UpdateLayeredWindow(preview,nullptr,nullptr,&size,dc,&origin,0,&blend,ULW_ALPHA);
        SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);
        return ok!=FALSE;
    }
    void previewMove(const RECT& current) {
        if(!board || board->hidden || !IsWindowVisible(h)) return;
        RECT target=current;
        if(!freeMove()) snap(target,0);
        if(EqualRect(&target,&current)) {
            if(preview) ShowWindow(preview,SW_HIDE);
            return;
        }
        int w=target.right-target.left,ht=target.bottom-target.top;
        RECT previous{};
        if(preview) GetWindowRect(preview,&previous);
        if(!preview) {
            preview=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_LAYERED|WS_EX_TRANSPARENT,
                L"STATIC",nullptr,WS_POPUP,target.left,target.top,w,ht,
                h,nullptr,GetModuleHandleW(nullptr),nullptr);
            if(!preview) return;
        }
        if(previous.right-previous.left!=w || previous.bottom-previous.top!=ht) {
            if(!drawPreview(w,ht)) {DestroyWindow(preview);preview=nullptr;return;}
        }
        SetWindowPos(preview,HWND_TOP,target.left,target.top,w,ht,SWP_NOACTIVATE|SWP_SHOWWINDOW);
    }
    void finishMove() {
        if(preview) {DestroyWindow(preview);preview=nullptr;}
        if(!moving) return;
        moving=false;
        if(freeMove() || IsIconic(h) || IsZoomed(h)) return;
        RECT current{};
        if(!GetWindowRect(h,&current)) return;
        RECT target=current;
        snap(target,0);
        if(!EqualRect(&target,&current))
            SetWindowPos(h,nullptr,target.left,target.top,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
    }
    int count() const {return int(model.files.size());}
    int top() const {return u(owner?42:note?48:detailed()?82:62);}
    int bottom() const {return height-u(owner?8:note?18:31);}
    int sizeIndex() const {return compact?listSize:gridSize;}
    int iconSize() const {return IconSizes[sizeIndex()];}
    int row() const {return u(iconSize()+(compact?20:showsSizes()?74:60));}
    int cols() const {return compact?1:std::max(1,(width-u(24))/u(66+iconSize()));}
    int cell() const {return (width-u(24))/cols();}
    int contents() const {return photo?0:note?noteHeight:((count()+cols()-1)/cols())*row();}
    int view() const {return std::max(1,bottom()-top());}
    int limit() const {return std::max(0,contents()-view());}
    RECT box(int i) const {
        int x=u(10)+(i%cols())*cell(),y=top()+i/cols()*row()-scroll;
        return {x,y,x+cell(),y+row()};
    }
    RECT thumb() const {
        int length=std::min(view(),std::max(u(24),MulDiv(view(),view(),std::max(1,contents()))));
        int y=top()+MulDiv(scroll,view()-length,std::max(1,limit()));
        return {width-u(9),y,width-u(5),y+length};
    }
    RECT action(int id) const {
        if(photo) return id==Menu?photoLayout().menu:RECT{};
        if(note) return id==Menu?RECT{width-u(42),u(5),width-u(10),u(37)}:RECT{};
        int x=width-u(id==GoHome?112:id==Views?78:44);
        return {x,u(11),x+u(32),u(43)};
    }
    int hit(POINT p) const {
        if(p.y<top() || p.y>=bottom() || p.x<u(10) || p.x>=u(10)+cols()*cell()) return -1;
        int i=(p.y-top()+scroll)/row()*cols()+(p.x-u(10))/std::max(1,cell());
        return i<count()?i:-1;
    }
    int control(POINT p) const {
        if(owner) return -1;
        for(int id:{GoHome,Views,Menu}) {
            if(id==GoHome && !away()) continue;
            RECT r=action(id); if(PtInRect(&r,p)) return id;
        }
        if(detailed()) for(int key:{ByName,ByDate,BySize}) {
            RECT r=column(key); if(PtInRect(&r,p)) return ColumnMenu+key;
        }
        return -1;
    }
    void paintAgain() {InvalidateRect(h,nullptr,FALSE);}
    void setScroll(int value) {
        closeChild();
        scroll=std::clamp(value,0,limit());hover=-1;paintAgain();
    }
    void focus(int index,bool extend=false) {
        if(!count()) return;
        index=std::clamp(index,0,count()-1);
        if(extend) pickRange(index,false);
        else pickOnly(index);
        reveal();
    }
    void reveal() {
        if(sel<0 || sel>=count()) return;
        RECT r=box(sel);
        if(r.top<top()) setScroll(scroll+r.top-top());
        else if(r.bottom>bottom()) setScroll(scroll+r.bottom-bottom());
        paintAgain();
    }
    void clearFonts() {
        for(auto f:{normal,bold,miniSize,symbol,tickFont,sizeFont,noteFont}) if(f) DeleteObject(f);
    }
    void fonts() {
        clearFonts();
        auto make=[this](int size,int weight,const wchar_t* face) {
            return CreateFontW(-u(size),0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
                OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,face);
        };
        normal=make(14,400,L"Segoe UI");bold=make(17,600,L"Segoe UI");
        noteFont=make(16,400,L"Segoe UI");
        miniSize=make(12,400,L"Segoe UI");sizeFont=make(10,400,L"Segoe UI");symbol=make(16,400,L"Segoe MDL2 Assets");
        tickFont=make(12,400,L"Segoe MDL2 Assets");
        // 28 December 2028, 20:58 UTC: two digits in every part of the date.
        constexpr ULONGLONG sample=135061234800000000;
        dateWidth=measure(miniSize,dateText(sample,true))+u(14);
        shortDateWidth=measure(miniSize,dateText(sample,false))+u(14);
    }
    ~Panel(){clearFonts();}
    int get(const wchar_t *key,int def) const {
        if(!board || board->ini.empty()) return def;
        return int(GetPrivateProfileIntW(section.c_str(),key,def,board->ini.c_str()));
    }
    void save() {
        if(owner || !board || board->ini.empty() || !h) return;
        if(original) {board->syncFrom(this);return;}
        auto put=[this](const wchar_t* key,const wstring& value) {
            WritePrivateProfileStringW(section.c_str(),key,value.c_str(),board->ini.c_str());
        };
        WINDOWPLACEMENT placement{sizeof placement};
        RECT r{};
        if(IsIconic(h) && GetWindowPlacement(h,&placement)) r=placement.rcNormalPosition;
        else GetWindowRect(h,&r);
        if(!displaced && !board->settling) rememberPlace(r);
        put(L"Monitor",place.monitor);
        put(L"MonitorX",std::to_wstring(place.x));put(L"MonitorY",std::to_wstring(place.y));
        put(L"MonitorW",std::to_wstring(place.w));put(L"MonitorH",std::to_wstring(place.h));
        put(L"MonitorDpi",std::to_wstring(place.dpi));
        put(L"X",std::to_wstring(r.left));put(L"Y",std::to_wstring(r.top));
        put(L"W",std::to_wstring(r.right-r.left));put(L"H",std::to_wstring(r.bottom-r.top));
        put(L"List",std::to_wstring(compact));put(L"Mode",std::to_wstring(mode));
        put(L"Locks",std::to_wstring(locks));
        put(L"Theme",std::to_wstring(theme));
        put(L"Transparency",std::to_wstring(transparency));put(L"Blur",std::to_wstring(blur));
        put(L"GridIcon",std::to_wstring(gridSize));put(L"ListIcon",std::to_wstring(listSize));
        put(L"Sort",std::to_wstring(sortKey));put(L"SortDown",std::to_wstring(sortDown));
        put(L"ListSizes",std::to_wstring(listSizes));put(L"GridSizes",std::to_wstring(gridSizes));
        put(L"Path",path);put(L"Home",folder()?home:L"");
        // Clear these when a folder takes over the section of a removed note.
        auto noteValue=[&](const wchar_t* key,const wstring& value) {
            WritePrivateProfileStringW(section.c_str(),key,note?value.c_str():nullptr,board->ini.c_str());
        };
        WritePrivateProfileStringW(section.c_str(),L"Photo",photo?L"1":nullptr,board->ini.c_str());
        WritePrivateProfileStringW(section.c_str(),L"Tilt",photo?std::to_wstring(photoTilt).c_str():nullptr,board->ini.c_str());
        noteValue(L"Note",L"1");noteValue(L"Color",std::to_wstring(noteColor));
        noteValue(L"Text",L"\""+escapeLines(noteText)+L"\"");
        // Quotes preserve spaces and are removed when Windows reads the value.
        put(L"Title",L"\""+customTitle+L"\"");
        board->syncFrom(this);
    }
    void load() {
        if(!board->ini.empty()) {
            wchar_t buf[32768]{};
            GetPrivateProfileStringW(section.c_str(),L"Path",L"",buf,32768,board->ini.c_str());
            path=buf;
            wchar_t name[256]{};
            GetPrivateProfileStringW(section.c_str(),L"Title",L"",name,256,board->ini.c_str());
            customTitle=name;
        }
        note=get(L"Note",0)!=0;
        if(note) {
            vector<wchar_t> value(NoteLimit*2+16);
            GetPrivateProfileStringW(section.c_str(),L"Text",L"",value.data(),DWORD(value.size()),board->ini.c_str());
            noteText=unescapeLines(value.data());
            noteColor=std::clamp(get(L"Color",0),0,NoteColorCount-1);
            path.clear();
        }
        photo=!note && get(L"Photo",0)!=0;
        if(photo) photoTilt=std::clamp(get(L"Tilt",-20),-100,100);
        if(folder() && path.empty() && section!=L"Panel") return;
        if(folder() && path.empty()) path=known(FOLDERID_Desktop);
        if(folder() && path.empty()) path=known(FOLDERID_Profile);
        if(folder()) {
            // Earlier versions did not store this folder.
            wchar_t saved[32768]{};
            if(!board->ini.empty()) GetPrivateProfileStringW(section.c_str(),L"Home",L"",saved,32768,board->ini.c_str());
            home=*saved?saved:path;
        }
        compact=get(L"List",0)!=0;
        // Earlier versions had one switch for position and size.
        locks=get(L"Locks",get(L"Pinned",0)?LockPlace:0)&(LockPlace|LockEdit);
        int savedTheme=get(L"Theme",Mica);
        theme=savedTheme>=0 && savedTheme<ThemeCount?Theme(savedTheme):Mica;
        if(note) theme=Classic;
        transparency=std::clamp(get(L"Transparency",ThemeDefault),ThemeDefault,100);
        blur=get(L"Blur",1)!=0;
        gridSize=std::clamp(get(L"GridIcon",2),0,LastSize);
        listSize=std::clamp(get(L"ListIcon",0),0,LastSize);
        sortKey=std::clamp(get(L"Sort",ByName),int(ByName),SortKeyCount-1);
        sortDown=get(L"SortDown",0)!=0;
        listSizes=get(L"ListSizes",board->listSizes)!=0;gridSizes=get(L"GridSizes",board->gridSizes)!=0;
        mode=std::clamp(get(L"Mode",Desktop),int(Desktop),int(Top));
    }
    void navigate(wstring dest,bool remember=true) {
        if(dest.empty()) return;
        closeChild();
        if(dest!=path) {
            if(remember) {
                if(history.size()>=64) history.erase(history.begin());
                history.push_back(path);
            }
            endBand();
            picked.clear();bandBase.clear();
            model=Result{};scroll=0;sel=mark=hover=-1;
            path=std::move(dest);
        }
        for(auto& known:measured) if(parent(known.first)==path) known.second.stale=true;
        busy=true; directory.request(path);paintAgain();
    }
    void update() {
        auto next=directory.take(); if(!next) return;
        fillSizes(next->files);
        if(sortKey!=ByName || sortDown) sortEntries(next->files,sortKey,sortDown);
        // New dates and sizes alone must not close an open list or move anything.
        const bool same=!busy && next->error==model.error &&
            std::equal(next->files.begin(),next->files.end(),model.files.begin(),model.files.end(),
                [](const Entry& a,const Entry& b) {return a.dir==b.dir && a.name==b.name;});
        if(same) {model=std::move(*next);requestSizes();paintAgain();return;}
        busy=false;
        show(std::move(*next));
        requestSizes();
        if(owner) placeFlyout();
        setScroll(scroll);
    }
    void show(Result next) {
        // Items keep their selection by name, since their places may change.
        auto nameAt=[this](int i) {return i>=0 && i<count()?model.files[i].name:wstring();};
        const wstring current=nameAt(sel),fixed=nameAt(mark);
        std::unordered_set<wstring> chosen,base;
        for(int i:picked) chosen.insert(nameAt(i));
        for(int i:bandBase) base.insert(nameAt(i));
        model=std::move(next);sel=mark=-1;
        picked.clear();bandBase.clear();
        for(int i=0;i<count();++i) {
            const auto& name=model.files[i].name;
            if(name==current) sel=i;
            if(name==fixed) mark=i;
            if(chosen.count(name)) picked.insert(i);
            if(base.count(name)) bandBase.insert(i);
        }
    }
    void closeChild() {
        KillTimer(h,HoverTimer);
        if(!child) return;
        KillTimer(h,LeaveTimer);
        if(IsWindow(child->h)) DestroyWindow(child->h);
        child.reset();
        expanded=-1;
        leaveSince=0;
        paintAgain();
    }
    void placeFlyout() {
        MONITORINFO info{sizeof info};
        if(!GetMonitorInfoW(MonitorFromRect(&anchor,MONITOR_DEFAULTTONEAREST),&info)) return;
        RECT work=info.rcWork;
        int w=std::min(u(272),int(work.right-work.left));
        int rows=busy?2:std::clamp(count(),1,12);
        int ht=std::min(top()+u(8)+rows*row(),int(work.bottom-work.top));
        int x=anchor.right;
        // Start on the roomier side, then keep the same direction for descendants.
        opensLeft=owner->owner?owner->opensLeft:anchor.left-work.left>work.right-anchor.right;
        if(x+w>work.right) opensLeft=true;
        if(anchor.left-w<work.left) opensLeft=false;
        if(opensLeft) x=anchor.left-w;
        x=std::clamp(x,int(work.left),int(work.right)-w);
        int y=anchor.top-top();
        if(owner->owner && opensLeft!=owner->opensLeft) y+=row();
        y=std::clamp(y,int(work.top),int(work.bottom)-ht);
        SetWindowPos(h,HWND_TOP,x,y,w,ht,SWP_NOACTIVATE|SWP_SHOWWINDOW);
    }
    void openChild() {
        KillTimer(h,HoverTimer);
        if(dragging || dropping || banding) return;
        // A list would cover the items while several are being selected.
        if((GetKeyState(VK_CONTROL)|GetKeyState(VK_SHIFT))&0x8000) return;
        const Board* shared=rootPanel()->board;
        if(shared && !shared->hoverLists) return;
        POINT cursor{};
        GetCursorPos(&cursor);
        if(WindowFromPoint(cursor)!=h || hover<0 || hover>=count() || hover==expanded) return;
        POINT local=cursor;ScreenToClient(h,&local);
        if(hit(local)!=hover || onTick(local) || !model.files[hover].dir) return;
        closeChild();
        auto next=std::make_unique<Panel>();
        next->owner=this;
        next->inheritLook(*this);
        next->mode=Floating;
        next->temporary=next->compact=true;
        next->path=join(path,model.files[hover].name);
        RECT r=box(hover);
        r.top=std::max(r.top,LONG(top()));
        if(owner) {r.left=0;r.right=width;}
        else if(compact) {
            r.left=std::max(r.left,local.x-u(24));
            r.right=std::min(r.right,local.x+u(24));
        }
        MapWindowPoints(h,nullptr,reinterpret_cast<POINT*>(&r),2);
        next->anchor=r;
        if(!CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,ClassName,AppName,WS_POPUP,
            r.left,r.top,u(272),u(122),h,nullptr,GetModuleHandleW(nullptr),next.get())) return;
        expanded=hover;
        child=std::move(next);
        child->placeFlyout();
        SetTimer(h,LeaveTimer,80,nullptr);
        paintAgain();
    }
    void checkPointer() {
        if(!child) return;
        POINT cursor{};GetCursorPos(&cursor);
        HWND under=WindowFromPoint(cursor);
        bool inside=under==h && hover==expanded;
        for(Panel* next=child.get();next;next=next->child.get()) {
            if(under==next->h) {inside=true;break;}
        }
        if(inside) leaveSince=0;
        else if(!leaveSince) leaveSince=GetTickCount64();
        else if(GetTickCount64()-leaveSince>=400) closeChild();
    }
    Panel* rootPanel() {
        Panel* root=this;
        while(root->owner) root=root->owner;
        return root;
    }
    void chooseChild(POINT p) {
        int index=hit(p);
        if(index<0 && p.y>=top()) return;
        Panel* root=rootPanel();
        // Opening an item closes the entire popup tree. Let this handler return first.
        root->pendingOpen=index<0?Entry{path,true}:Entry{join(path,model.files[index].name),model.files[index].dir};
        PostMessageW(root->h,OpenFlyoutItem,0,0);
    }
    void requestShellMenu(POINT pt) {
        Panel* root=rootPanel();
        if(root->activeMenu || !root->shellTargets.empty()) return;
        if(pt.x==-1 && pt.y==-1) GetCursorPos(&pt);
        POINT local=pt;
        ScreenToClient(h,&local);
        int index=hit(local);
        if(index<0) return;
        closeChild();
        if(!picked.count(index)) pickOnly(index);
        root->shellTargets=pickedPaths();
        // Host the modal menu on the widget, since shell actions can remove the flyout.
        PostMessageW(root->h,ShowShellMenu,0,MAKELPARAM(pt.x,pt.y));
    }
    void showShellMenu(POINT pt) {
        if(activeMenu || shellTargets.empty()) return;
        ShellMenu menu;
        activeMenu=&menu;
        menu.show(h,shellTargets,pt);
        activeMenu=nullptr;
        shellTargets.clear();
        for(Panel* panel=this;panel;panel=panel->child.get()) {
            panel->leaveSince=0;
            if(panel->owner) panel->pickOnly(-1);
            // Take any directory change that arrived during the modal menu loop.
            PostMessageW(panel->h,Updated,0,0);
        }
    }
    void label(HDC dc,HFONT font,const wstring& value,RECT r,COLORREF color,
               UINT fmt=DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS) {
        // Muted text needs a predictable background to be readable.
        COLORREF front=transparency>=30 && color==colors().dim?colors().text:color;
        if(!layeredText || !surface.text(dc,font,value,r,front,fmt)) ::label(dc,font,value,r,front,fmt);
    }
    void paint(HDC dc,DWORD* pixels=nullptr) {
        layeredText=pixels!=nullptr;
        SetBkMode(dc,TRANSPARENT);
        if(pixels) surface.background(pixels,width,height,dpi);
        else fill(dc,{0,0,width,height},colors().base);
        if(owner) {
            label(dc,bold,title(path),{u(16),0,width-u(12),u(39)},colors().accent);
            divider(dc,u(12),top()-u(4));
        } else paintHeader(dc);
        paintContents(dc);
        if(owner) return;
        paintStatus(dc);
    }
    void renderWindow(HDC dc,bool live) {
        if(width<=0 || height<=0) return;
        BITMAPINFO info{};
        auto& header=info.bmiHeader;
        header.biSize=sizeof header;header.biWidth=width;header.biHeight=-height;
        header.biPlanes=1;header.biBitCount=32;
        void* bits=nullptr;
        HDC buffer=CreateCompatibleDC(dc);
        HBITMAP bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);
        if(buffer && bitmap) {
            auto old=SelectObject(buffer,bitmap);
            auto pixels=static_cast<DWORD*>(bits);
            if(photo) {
                // The button appears only while the pointer is over the photo.
                int state=!tracking || titlePress?0:button==Menu?2:1;
                drawPhotoCard(pixels,width,height,dpi,photoTilt,photoImage.get(),customTitle,
                    tr(photoBusy?Text::Loading:Text::PhotoMissing),state,locks!=0);
            } else {
                paint(buffer,pixels);
                GdiFlush();
                surface.composite(pixels,live);
            }
            BitBlt(dc,0,0,width,height,buffer,0,0,SRCCOPY);
            SelectObject(buffer,old);
        } else paint(dc);
        if(bitmap) DeleteObject(bitmap);
        if(buffer) DeleteDC(buffer);
    }
    void tile(HDC dc,RECT r,bool active) {
        if(surface.glassTile(dc,r,active)) return;
        const auto& c=colors();
        roundBox(dc,r,active?c.selection:c.hover,u(c.radius));
    }
    // Liquid Glass has no dividers, and those of Mica are translucent.
    void divider(HDC dc,int margin,int y) {
        const RECT r{margin,y,width-margin,y+1};
        if(theme!=LiquidGlass && !surface.veil(dc,r,0.16)) fill(dc,r,colors().line);
    }
    void paintHeader(HDC dc) {
        const auto& c=colors();
        if(note) {
            fill(dc,{u(16),u(41),width-u(16),u(41)+1},c.line);
            RECT r=action(Menu);
            if(button==Menu) tile(dc,r,false);
            label(dc,symbol,L"\xE712",r,c.dim,DT_CENTER|DT_SINGLELINE|DT_VCENTER);
            label(dc,bold,heading(),titleBox(),c.text);
            return;
        }
        // The buttons of Liquid Glass share a raised capsule.
        if(theme==LiquidGlass)
            surface.liquid(dc,{width-u(away()?114:80),u(9),width-u(10),u(45)},u(18),RGB(255,255,255),0.16,0.8,true);
        divider(dc,u(15),u(53));
        divider(dc,u(15),bottom()+u(3));
        for(int id:{GoHome,Views,Menu}) {
            if(id==GoHome && !away()) continue;
            RECT r=action(id);
            if(id==button) tile(dc,r,false);
            const wchar_t* glyph=id==GoHome?L"\xE80F":id==Views?(compact?L"\xE80A":L"\xEA37"):L"\xE712";
            label(dc,symbol,glyph,r,c.dim,DT_CENTER|DT_SINGLELINE|DT_VCENTER);
        }
        label(dc,bold,heading(),titleBox(),c.text);
        if(detailed()) paintColumns(dc);
    }
    void paintContents(HDC dc) {
        const auto& c=colors();
        int saved=SaveDC(dc);
        IntersectClipRect(dc,0,top(),width,bottom());
        if(note) {
            RECT r=noteBox();
            r.top-=scroll;r.bottom=r.top+std::max(noteHeight,u(24));
            if(noteText.empty()) label(dc,noteFont,tr(Text::NoteHint),r,c.dim,
                DT_WORDBREAK|(rightToLeft()?DT_RIGHT|DT_RTLREADING:DT_LEFT));
            else label(dc,noteFont,noteText,r,c.text,NoteFormat);
            RestoreDC(dc,saved);
            if(limit()>0) roundBox(dc,thumb(),c.dim,u(4));
            return;
        }
        int first=scroll/row()*cols();
        const bool details=detailed();
        const auto shown=details?columns():Columns{};
        const RECT dates=column(ByDate),sizes=column(BySize);
        for(int i=first;i<count();++i) {
            RECT r=box(i);if(r.top>=bottom())break;
            auto& f=model.files[i];
            const wstring name=shownName(f);
            const bool chosen=picked.count(i)!=0;
            if(chosen || i==hover || i==expanded || i==dropItem)
                tile(dc,{r.left+u(2),r.top+u(1),r.right-u(2),r.bottom-u(1)},chosen || i==dropItem);
            int size=u(iconSize());
            int x=compact?r.left+u(!owner?32:opensLeft?24:12):(r.left+r.right-size)/2;
            int y=r.top+u(10);
            icons.draw(dc,surface,x,y,size,path,f);
            if(!owner && (chosen || i==hover)) paintTick(dc,i,chosen);
            if(compact) {
                label(dc,normal,name,{x+size+u(10),r.top,r.right-u(owner && f.dir && !opensLeft?26:8)-shown.date-shown.size,r.bottom},c.text);
                constexpr UINT right=DT_RIGHT|DT_VCENTER|DT_SINGLELINE;
                if(shown.date) label(dc,miniSize,dateText(f.time,shown.time),{dates.left,r.top,dates.right,r.bottom},c.dim,right);
                if(shown.size) label(dc,miniSize,sizeLabel(f),{sizes.left,r.top,sizes.right,r.bottom},c.dim,right);
                if(owner && f.dir) {
                    int arrow=opensLeft?r.left:r.right-u(20);
                    label(dc,symbol,opensLeft?L"\xE76B":L"\xE76C",{arrow,r.top,arrow+u(20),r.bottom},c.dim);
                }
            }
            else {
                const bool withSize=showsSizes();
                constexpr UINT format=DT_CENTER|DT_WORDBREAK|DT_EDITCONTROL|DT_END_ELLIPSIS;
                RECT txt{r.left+u(5),y+size+u(5),r.right-u(5),r.bottom-u(withSize?21:7)};
                label(dc,normal,name,txt,c.text,format);
                if(withSize) {
                    // The size follows the name, which takes one or two lines.
                    RECT used=txt;
                    auto old=SelectObject(dc,normal);
                    DrawTextW(dc,name.c_str(),int(name.size()),&used,format|DT_NOPREFIX|DT_CALCRECT);
                    SelectObject(dc,old);
                    const int line=std::min(used.bottom,txt.bottom);
                    constexpr COLORREF blue=RGB(140,205,255);
                    label(dc,sizeFont,sizeLabel(f),{txt.left,line,txt.right,line+u(14)},blue,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
                }
            }
        }
        if(!count()) {
            const wchar_t* state=tr(busy?Text::Loading:model.error?Text::AccessFailed:Text::EmptyFolder);
            const UINT reading=rightToLeft()?DT_RTLREADING:0;
            if(owner) {
                label(dc,normal,state,{u(16),top(),width-u(12),bottom()},c.dim,
                    DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|(reading?reading|DT_RIGHT:DT_LEFT));
                RestoreDC(dc,saved);
                return;
            }
            int mid=(top()+bottom())/2;
            label(dc,bold,state,{0,mid-u(27),width,mid},c.text,reading|DT_CENTER|DT_SINGLELINE|DT_VCENTER);
            label(dc,normal,busy?L"":tr(model.error?Text::RetryHint:Text::EmptyHint),
                {0,mid,width,mid+u(28)},c.dim,reading|DT_CENTER|DT_SINGLELINE|DT_VCENTER);
        }
        if(banding && (bandStart.x!=bandEnd.x || bandStart.y!=bandEnd.y)) {
            const RECT r=band();
            const int line=std::max(1,u(1));
            fill(dc,{r.left,r.top,r.right,r.top+line},c.accent);fill(dc,{r.left,r.bottom-line,r.right,r.bottom},c.accent);
            fill(dc,{r.left,r.top,r.left+line,r.bottom},c.accent);fill(dc,{r.right-line,r.top,r.right,r.bottom},c.accent);
        }
        RestoreDC(dc,saved);
        if(limit()>0 && !surface.liquid(dc,thumb(),u(4),c.text,0.4)) roundBox(dc,thumb(),c.dim,u(4));
        if(dropping && dropItem<0) {
            const RECT r{u(6),top()-u(4),width-u(6),bottom()};
            fill(dc,{r.left,r.top,r.right,r.top+u(2)},c.accent);fill(dc,{r.left,r.bottom-u(2),r.right,r.bottom},c.accent);
            fill(dc,{r.left,r.top,r.left+u(2),r.bottom},c.accent);fill(dc,{r.right-u(2),r.top,r.right,r.bottom},c.accent);
        }
    }
    void paintStatus(HDC dc) {
        const auto& c=colors();
        int cy=height-u(14);
        if(!note) paintFolderStatus(dc,cy);
        // The padlock takes the resize grip's place, or stands next to it.
        if(locks) {
            int right=width-u(locked(LockSize)?2:20);
            label(dc,symbol,L"\xE72E",{right-u(20),cy-u(12),right,cy+u(12)},c.accent);
        }
        if(locked(LockSize)) return;
        for(int i=0;i<3;i++) for(int j=0;j<3-i;j++) {
            int x=width-u(6+4*i),y=height-u(6+4*j);
            fill(dc,{x,y,x+u(2),y+u(2)},c.dim);
        }
    }
    void paintFolderStatus(HDC dc,int cy) {
        const auto& c=colors();
        const RECT dot{u(18),cy-u(3),u(24),cy+u(3)};
        const COLORREF state=busy?c.dim:model.watching&&!model.error?c.accent:RGB(252,179,97);
        if(!surface.liquid(dc,dot,u(3),state,1)) roundBox(dc,dot,state,u(6));
        wstring msg=busy?wstring(tr(Text::Loading)):
            model.error?wstring(tr(Text::AccessError))+L" · "+std::to_wstring(model.error):
            tr(Text::ItemCount,std::to_wstring(count()));
        if(!busy && !model.error && !model.watching) msg+=L" · "+wstring(tr(Text::RefreshHint));
        if(picked.size()==1) msg+=L"   /   "+shownName(model.files[*picked.begin()]);
        else if(picked.size()>1) msg+=L"   /   "+tr(Text::SelectedCount,std::to_wstring(picked.size()));
        label(dc,miniSize,msg,{u(31),cy-u(12),width-u(105),cy+u(12)},c.dim);
        label(dc,miniSize,tr(mode==Desktop?Text::StatusDesktop:mode==Top?Text::StatusTop:Text::StatusWindow),
            {width-u(103),cy-u(12),width-u(locks && !locked(LockSize)?42:24),cy+u(12)},c.dim,DT_RIGHT|DT_VCENTER|DT_SINGLELINE);
    }

    void placeAfter(HWND preceding) {
        SetWindowPos(h,preceding,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOSENDCHANGING);
    }
    void position() {
        placeAfter(mode==Desktop?HWND_BOTTOM:mode==Top?HWND_TOPMOST:HWND_NOTOPMOST);
        if(mode==Desktop && board) board->checkDesktop();
        paintAgain();
    }
    void addTray() {
        if(temporary || !board || board->widgets.empty() || board->widgets.front().get()!=this) return;
        nid.cbSize=sizeof nid;nid.hWnd=h;nid.uID=1;nid.uFlags=NIF_ICON|NIF_MESSAGE|NIF_TIP;
        nid.uCallbackMessage=Tray;
        const HICON icon=appIcon(GetSystemMetrics(SM_CXSMICON));
        nid.hIcon=icon?icon:LoadIconW(nullptr,IDI_APPLICATION);
        wcscpy_s(nid.szTip,AppName);
        trayAdded=Shell_NotifyIconW(NIM_ADD,&nid)!=FALSE;
        if(icon) DestroyIcon(icon);
    }
    void loadPhoto() {
        photoImage.reset();
        photoBusy=!path.empty();
        paintAgain();
        const UINT serial=++photoSerial;
        if(path.empty()) return;
        // A slow drive must not hold up the other widgets.
        std::thread([window=h,file=path,serial] {
            HRESULT hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
            auto result=std::make_unique<std::shared_ptr<PhotoImage>>();
            try {*result=decodePhoto(file);} catch(const std::bad_alloc&) {}
            if(PostMessageW(window,PhotoReady,serial,reinterpret_cast<LPARAM>(result.get()))) result.release();
            if(SUCCEEDED(hr)) CoUninitialize();
        }).detach();
    }
    void showPhoto(std::shared_ptr<PhotoImage> image) {
        photoImage=std::move(image);
        photoBusy=false;
        paintAgain();
        if(!std::exchange(fitPhoto,false) || !photoImage || locked(LockSize)) return;
        SIZE size=photoWindowSize(*photoImage,dpi,photoTilt);
        RECT r{};
        GetWindowRect(h,&r);
        MONITORINFO info{sizeof info};
        if(!GetMonitorInfoW(MonitorFromRect(&r,MONITOR_DEFAULTTONEAREST),&info)) return;
        int x=std::clamp(int(r.left),int(info.rcWork.left),std::max(int(info.rcWork.left),int(info.rcWork.right-size.cx)));
        int y=std::clamp(int(r.top),int(info.rcWork.top),std::max(int(info.rcWork.top),int(info.rcWork.bottom-size.cy)));
        SetWindowPos(h,nullptr,x,y,size.cx,size.cy,SWP_NOZORDER|SWP_NOACTIVATE);
        save();
    }
    void pickPhoto(bool add) {
        Microsoft::WRL::ComPtr<IFileOpenDialog> dialog;
        if(FAILED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&dialog)))) return;
        COMDLG_FILTERSPEC filter{tr(Text::Photos),
            PhotoTypes};
        dialog->SetFileTypes(1,&filter);
        DWORD opts=0;dialog->GetOptions(&opts);
        dialog->SetOptions(opts|FOS_FORCEFILESYSTEM|FOS_FILEMUSTEXIST|FOS_DONTADDTORECENT|(add?FOS_ALLOWMULTISELECT:0));
        dialog->SetTitle(tr(add?Text::AddPhoto:Text::ChangePhoto));
        Microsoft::WRL::ComPtr<IShellItemArray> items;
        if(FAILED(dialog->Show(h)) || FAILED(dialog->GetResults(&items))) return;
        DWORD n=0;items->GetCount(&n);
        bool failed=false;
        for(DWORD i=0;i<n;++i) {
            Microsoft::WRL::ComPtr<IShellItem> item;
            PWSTR str=nullptr;
            if(FAILED(items->GetItemAt(i,&item)) || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH,&str))) continue;
            if(add) failed|=!board->create(str,false,h,Kind::Photo);
            else {path=str;fitPhoto=true;loadPhoto();}
            CoTaskMemFree(str);
        }
        if(add) board->saveLayout();
        else save();
        if(failed) notify(h,Text::CreateFailed,AppName);
    }
    void pick(bool add) {
        IFileOpenDialog* dialog=nullptr;
        if(FAILED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&dialog)))) return;
        DWORD opts=0;dialog->GetOptions(&opts);
        if(add) opts|=FOS_ALLOWMULTISELECT;
        dialog->SetOptions(opts|FOS_PICKFOLDERS|FOS_FORCEFILESYSTEM|FOS_PATHMUSTEXIST|FOS_DONTADDTORECENT);
        dialog->SetTitle(tr(add?Text::PickAdd:Text::PickChange));
        IShellItemArray* items=nullptr;
        if(SUCCEEDED(dialog->Show(h)) && SUCCEEDED(dialog->GetResults(&items))) {
            DWORD n=0;items->GetCount(&n);
            bool failed=false;
            for(DWORD i=0;i<n;++i) {
                IShellItem* item=nullptr;
                if(FAILED(items->GetItemAt(i,&item))) continue;
                PWSTR str=nullptr;
                if(SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH,&str))) {
                    if(!add) {home=str;navigate(str);}
                    else if(!board->create(str,false,h)) failed=true;
                    CoTaskMemFree(str);
                }
                item->Release();
            }
            items->Release();
            if(add) board->saveLayout();
            if(failed) notify(h,Text::CreateFailed,AppName);
        }
        dialog->Release();
    }
    static LRESULT CALLBACK titleProc(HWND edit,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR data) {
        HWND panel=reinterpret_cast<HWND>(data);
        if(msg==WM_KEYDOWN && (wp==VK_RETURN || wp==VK_ESCAPE)) {
            PostMessageW(panel,TitleEdited,wp==VK_RETURN,reinterpret_cast<LPARAM>(edit));
            return 0;
        }
        if(msg==WM_CHAR && (wp==VK_RETURN || wp==VK_ESCAPE)) return 0;
        if(msg==WM_KILLFOCUS) PostMessageW(panel,TitleEdited,TRUE,reinterpret_cast<LPARAM>(edit));
        if(msg==WM_CLOSE) {PostMessageW(panel,TitleEdited,FALSE,reinterpret_cast<LPARAM>(edit));return 0;}
        if(msg==WM_NCDESTROY) RemoveWindowSubclass(edit,titleProc,id);
        return DefSubclassProc(edit,msg,wp,lp);
    }
    void editTitle() {
        if(owner || titleEdit || locked(LockEdit)) return;
        // A separate opaque window: child controls lose their alpha on glass.
        RECT r=titleBox();
        MapWindowPoints(h,nullptr,reinterpret_cast<POINT*>(&r),2);
        titleEdit=CreateWindowExW(WS_EX_TOOLWINDOW,L"EDIT",heading().c_str(),
            WS_POPUP|WS_BORDER|ES_AUTOHSCROLL,r.left-u(4),r.top,r.right-r.left+u(4),r.bottom-r.top,
            h,nullptr,GetModuleHandleW(nullptr),nullptr);
        if(!titleEdit) return;
        SetWindowSubclass(titleEdit,titleProc,1,reinterpret_cast<DWORD_PTR>(h));
        SendMessageW(titleEdit,WM_SETFONT,reinterpret_cast<WPARAM>(bold),TRUE);
        SendMessageW(titleEdit,EM_SETLIMITTEXT,100,0);
        SendMessageW(titleEdit,EM_SETSEL,0,-1);
        if(board && board->hidden) return;
        ShowWindow(titleEdit,SW_SHOW);
        SetForegroundWindow(titleEdit);SetFocus(titleEdit);
    }
    void finishTitle(bool accept) {
        HWND edit=std::exchange(titleEdit,nullptr);
        if(accept) {
            wchar_t buf[128]{};
            GetWindowTextW(edit,buf,128);
            wstring name=buf;
            auto start=name.find_first_not_of(L" \t"),end=name.find_last_not_of(L" \t");
            name=start==wstring::npos?L"":name.substr(start,end-start+1);
            // Leaving the folder's own name untouched keeps it automatic.
            if(name!=heading()) customTitle=name;
        }
        DestroyWindow(edit);
        paintAgain();
        if(accept) save();
    }
    static constexpr UINT NoteFormat=DT_LEFT|DT_WORDBREAK|DT_EDITCONTROL|DT_EXPANDTABS|DT_NOPREFIX;
    void measureNote() {
        if(!note || width<=0) return;
        HDC dc=GetDC(h);
        auto old=SelectObject(dc,noteFont);
        RECT r{0,0,std::max(1,width-u(32)),0};
        // A final line break has no height of its own in DrawText.
        wstring value=noteText+L" ";
        DrawTextW(dc,value.c_str(),int(value.size()),&r,NoteFormat|DT_CALCRECT);
        SelectObject(dc,old);ReleaseDC(h,dc);
        noteHeight=r.bottom;
        scroll=std::clamp(scroll,0,limit());
        paintAgain();
    }
    static LRESULT CALLBACK noteProc(HWND edit,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR data) {
        HWND panel=reinterpret_cast<HWND>(data);
        // Escape, a click elsewhere and closing all keep what was written.
        if((msg==WM_KEYDOWN && wp==VK_ESCAPE) || msg==WM_CLOSE || msg==WM_KILLFOCUS)
            PostMessageW(panel,TitleEdited,TRUE,reinterpret_cast<LPARAM>(edit));
        if(msg==WM_CLOSE || (msg==WM_KEYDOWN && wp==VK_ESCAPE) || (msg==WM_CHAR && wp==VK_ESCAPE)) return 0;
        if(msg==WM_CHAR && wp==1) {SendMessageW(edit,EM_SETSEL,0,-1);return 0;} // Ctrl+A
        if(msg==WM_NCDESTROY) RemoveWindowSubclass(edit,noteProc,id);
        return DefSubclassProc(edit,msg,wp,lp);
    }
    void editNote(const POINT* at=nullptr) {
        if(!note || noteEdit || locked(LockEdit)) return;
        RECT r=noteBox();
        r.right=width-u(4);
        POINT corner{r.left,r.top};
        ClientToScreen(h,&corner);
        // Like the title, edit in an opaque window over the paper.
        noteEdit=CreateWindowExW(WS_EX_TOOLWINDOW,L"EDIT",nullptr,
            WS_POPUP|ES_MULTILINE|ES_AUTOVSCROLL|ES_WANTRETURN|(limit()?WS_VSCROLL:0),
            corner.x,corner.y,r.right-r.left,r.bottom-r.top,h,nullptr,GetModuleHandleW(nullptr),nullptr);
        if(!noteEdit) return;
        SetWindowSubclass(noteEdit,noteProc,1,reinterpret_cast<DWORD_PTR>(h));
        SendMessageW(noteEdit,WM_SETFONT,reinterpret_cast<WPARAM>(noteFont),FALSE);
        SendMessageW(noteEdit,EM_SETLIMITTEXT,NoteLimit,0);
        RECT text{0,0,width-u(32),r.bottom-r.top};
        SendMessageW(noteEdit,EM_SETRECTNP,0,reinterpret_cast<LPARAM>(&text));
        SetWindowTextW(noteEdit,noteText.c_str());
        TEXTMETRICW metrics{};
        HDC dc=GetDC(noteEdit);
        auto old=SelectObject(dc,noteFont);
        GetTextMetricsW(dc,&metrics);
        SelectObject(dc,old);ReleaseDC(noteEdit,dc);
        int caret=int(noteText.size());
        if(at) {
            SendMessageW(noteEdit,EM_LINESCROLL,0,scroll/std::max(1L,metrics.tmHeight));
            int found=LOWORD(SendMessageW(noteEdit,EM_CHARFROMPOS,0,MAKELPARAM(at->x-r.left,at->y-r.top)));
            if(found!=0xffff) caret=std::min(caret,found);
        }
        SendMessageW(noteEdit,EM_SETSEL,caret,caret);
        SendMessageW(noteEdit,EM_SCROLLCARET,0,0);
        if(board && board->hidden) return;
        ShowWindow(noteEdit,SW_SHOW);
        SetForegroundWindow(noteEdit);SetFocus(noteEdit);
    }
    void readNote() {
        if(!noteEdit) return;
        int size=GetWindowTextLengthW(noteEdit);
        wstring value(size_t(size)+1,L'\0');
        value.resize(size_t(GetWindowTextW(noteEdit,value.data(),size+1)));
        noteText=std::move(value);
        measureNote();
    }
    void finishNote() {
        readNote();
        KillTimer(h,NoteTimer);
        DestroyWindow(std::exchange(noteEdit,nullptr));
        save();
    }
    void execute(int command,wstring target=L"",bool dir=false) {
        closeChild();
        if(command>=NoteColorMenu && command<NoteColorMenu+NoteColorCount) {
            noteColor=command-NoteColorMenu;
            applySurface();
            paintAgain();save();return;
        }
        if(locked(LockEdit) && (command==Choose || command==RemoveWidget)) return;
        if(photo) {
            if(command>=SizeMenu) return;
            switch(command) {
            case Back:case Up:case Explorer:case List:case Grid:case Views:return;
            case Choose:pickPhoto(false);return;
            case Refresh:loadPhoto();return;
            case Tilted:photoTilt=photoTilt?0:-20;paintAgain();save();return;
            case Open:case Reveal:case Copy:
                if(path.empty()) return;
                target=path;dir=false;
                break;
            }
        }
        if(note) {
            // Folder commands have no meaning here.
            if((command>=SizeMenu && command<ThemeMenu+ThemeCount) || command>=SortMenu) return;
            switch(command) {
            case Back:case Up:case Choose:case Explorer:case Refresh:case Reveal:
            case List:case Grid:case Views:return;
            case Open:editNote();return;
            case Copy:target=noteText;break;
            }
        }
        if(command>=ThemeMenu && command<ThemeMenu+ThemeCount) {
            theme=Theme(command-ThemeMenu);
            applySurface();
            paintAgain();save();return;
        }
        if(command>=ThemeLook && command<=TransparencyMenu+10) {
            transparency=command==ThemeLook?ThemeDefault:(command-TransparencyMenu)*10;
            if(command==ThemeLook) blur=true;
            applySurface();
            paintAgain();save();return;
        }
        if(command==BlurOff || command==BlurOn) {
            // System materials have a fixed blur, so switch to a custom look.
            if(transparency==ThemeDefault) transparency=themeTransparency(theme);
            blur=command==BlurOn;
            applySurface();
            paintAgain();save();return;
        }
        if(command==GoHome) {
            if(away()) {navigate(home);save();}
            return;
        }
        if(command==ShowSizes) {
            setSizes(compact,!showsSizes());
            reveal();return;
        }
        if(command>=SortMenu) {
            const int key=command-(command>=ColumnMenu?ColumnMenu:SortMenu);
            if(command==SortUp || command==SortDown) sortBy(sortKey,command==SortDown);
            // Clicking the same column again reverses it. A new order starts
            // with the latest or the largest file.
            else if(key==sortKey) {if(command>=ColumnMenu) sortBy(key,!sortDown);}
            else if(key<SortKeyCount) sortBy(key,key==ByDate || key==BySize);
            requestSizes();
            save();return;
        }
        if(command>=SizeMenu && command<=SizeMenu+LastSize) {
            (compact?listSize:gridSize)=command-SizeMenu;
            setScroll(0);
            reveal();
            save();return;
        }
        if(target.empty() && picked.size()==1) {
            const auto& item=model.files[*picked.begin()];
            target=join(path,item.name);dir=item.dir;
        } else if(target.empty() && picked.size()>1) {
            if(command==Open) {openPicked();return;}
            if(command==Copy) for(const auto& file:pickedPaths()) target+=(target.empty()?L"":L"\r\n")+file;
        }
        switch(command) {
        case Back:
            if(!history.empty()) {
                wstring dest=history.back(); history.pop_back(); navigate(dest,false);
            } else navigate(parent(path),false);
            break;
        case Up: navigate(parent(path));break;
        case Choose: pick(false);break;
        case AddWidget: pick(true);break;
        case AddNote:
            if(!board || !board->createNote(h)) notify(h,Text::CreateFailed,AppName);
            return;
        case AddPhoto: if(board) pickPhoto(true);return;
        case RemoveWidget:
            if(!noteText.empty() && !board->hidden && MessageBoxW(h,tr(Text::DeleteNote),AppName,
                MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION|(rightToLeft()?MB_RTLREADING|MB_RIGHT:0))!=IDYES) return;
            board->remove(this);return;
        case SelectAll: if(folder()) pickAll();return;
        case Rename: editTitle();return;
        case Settings: if(board && !board->ini.empty()) board->openSettings(h);return;
        case Pin: locks=locked(LockPlace)?locks&~LockPlace:locks|LockPlace;paintAgain();break;
        case PinPosition: locks^=LockMove;paintAgain();break;
        case PinSize: locks^=LockSize;paintAgain();break;
        case LockEditing: locks^=LockEdit;paintAgain();break;
        case PinAll: {
            if(!board) return;
            const bool release=board->allPinned();
            for(auto& widget:board->widgets) {
                widget->locks=release?widget->locks&~LockPlace:widget->locks|LockPlace;
                widget->paintAgain();widget->save();
            }
            return;
        }
        case Open: case Explorer:
            if(command==Explorer) target=path;
            else if(target.empty())break;
            else if(dir){navigate(target);break;}
            if((INT_PTR)ShellExecuteW(h,L"open",target.c_str(),nullptr,nullptr,SW_SHOWNORMAL)<=32)
                notify(h,Text::OpenFailed,AppName);
            break;
        case Copy:
            if(!target.empty() && OpenClipboard(h)) {
                SIZE_T n=(target.size()+1)*sizeof(wchar_t);
                HGLOBAL mem=GlobalAlloc(GMEM_MOVEABLE,n);
                if(mem) {
                    if(void* ptr=GlobalLock(mem)) {
                        memcpy(ptr,target.c_str(),n);GlobalUnlock(mem);
                        EmptyClipboard();
                        if(SetClipboardData(CF_UNICODETEXT,mem)) mem=nullptr;
                    }
                    if(mem) GlobalFree(mem);
                }
                CloseClipboard();
            }
            break;
        case Reveal:
            if(!target.empty()) {
                auto pidl=ILCreateFromPathW(target.c_str());
                if(pidl){SHOpenFolderAndSelectItems(pidl,0,nullptr,0);ILFree(pidl);}
            }
            break;
        case Refresh: navigate(path,false);break;
        case List: case Grid: case Views:
            compact=command==Views?!compact:command==List;
            requestSizes();setScroll(0);reveal();break;
        case Desktop: case Floating: case Top:
            mode=command;position();break;
        case Quit: PostQuitMessage(0);return;
        }
        save();
    }
    void popup(POINT pt) {
        closeChild();
        HMENU m=CreatePopupMenu();
        auto item=[](HMENU menu,int id,const wstring& name,bool checked) {
            AppendMenuW(menu,MF_STRING|(checked?MF_CHECKED:0),id,name.c_str());
        };
        auto add=[&](int id,Text name,const wchar_t* keys=L"",bool checked=false) {
            item(m,id,tr(name)+wstring(*keys?L"\t":L"")+keys,checked);
        };
        auto submenu=[&](HMENU menu,Text name) {
            AppendMenuW(m,MF_POPUP,reinterpret_cast<UINT_PTR>(menu),tr(name));
        };
        auto sep=[&]{AppendMenuW(m,MF_SEPARATOR,0,nullptr);};
        add(AddWidget,Text::AddWidget,L"Ctrl+N");
        add(AddNote,Text::AddNote,L"Ctrl+Shift+N");
        add(AddPhoto,Text::AddPhoto,L"Ctrl+Shift+P");
        if(photo) {
            sep();
            if(photoImage) {add(Open,Text::Open,L"Enter");add(Reveal,Text::Reveal);add(Copy,Text::CopyPath,L"Ctrl+C");}
            add(Choose,Text::ChangePhoto,L"Ctrl+O");
        }
        else if(note) add(Copy,Text::CopyNote,L"Ctrl+C");
        else add(Choose,Text::ChangeFolder,L"Ctrl+O");
        add(Rename,photo?Text::ChangeCaption:Text::ChangeTitle,L"F2");
        if(board && board->widgets.size()>1) add(RemoveWidget,Text::RemoveWidget);
        sep();
        if(photo) add(Tilted,Text::Tilted,L"",photoTilt!=0);
        else if(note) {
            HMENU paper=CreatePopupMenu();
            constexpr Text names[NoteColorCount]={Text::Yellow,Text::Pink,Text::Green,Text::Blue,Text::Purple};
            for(int i=0;i<NoteColorCount;++i) item(paper,NoteColorMenu+i,tr(names[i]),i==noteColor);
            submenu(paper,Text::NoteColor);
        } else {
        if(count()) add(SelectAll,Text::SelectAll,L"Ctrl+A");
        add(Explorer,Text::Explore,L"Ctrl+E");
        if(away()) add(GoHome,Text::GoHome,L"Alt+Home");
        add(Up,Text::ParentFolder,L"Alt+↑");add(Refresh,Text::Refresh,L"F5");sep();
        add(Grid,Text::IconGrid,L"",!compact);add(List,Text::CompactList,L"",compact);
        HMENU orders=CreatePopupMenu();
        constexpr Text keys[SortKeyCount]={Text::SortName,Text::SortDate,Text::SortSize,Text::SortType};
        for(int i=0;i<SortKeyCount;++i) item(orders,SortMenu+i,tr(keys[i]),i==sortKey);
        AppendMenuW(orders,MF_SEPARATOR,0,nullptr);
        item(orders,SortUp,tr(Text::Ascending),!sortDown);
        item(orders,SortDown,tr(Text::Descending),sortDown);
        submenu(orders,Text::SortBy);
        add(ShowSizes,Text::ShowSizes,L"",showsSizes());
        HMENU sizes=CreatePopupMenu();
        for(int i=0;i<=LastSize;++i) {
            wstring caption=std::to_wstring(IconSizes[i])+L" px";
            AppendMenuW(sizes,MF_STRING|(i==sizeIndex()?MF_CHECKED:0),SizeMenu+i,caption.c_str());
        }
        submenu(sizes,Text::IconSize);
        HMENU themes=CreatePopupMenu();
        for(int i=0;i<ThemeCount;++i)
            item(themes,ThemeMenu+i,themeName(Theme(i)),i==theme);
        submenu(themes,Text::ThemeMenu);
        }
        if(!photo) {
        const bool custom=transparency!=ThemeDefault;
        HMENU levels=CreatePopupMenu();
        item(levels,ThemeLook,tr(Text::ThemeDefault),!custom);
        AppendMenuW(levels,MF_SEPARATOR,0,nullptr);
        for(int i=0;i<=10;++i) {
            wstring caption=std::to_wstring(i*10);
            caption=!wcscmp(languages[currentLanguage].code,L"tr")?L"%"+caption:caption+L"%";
            if(i==0 || i==10) caption+=L" ("+wstring(tr(i?Text::Transparent:Text::Opaque))+L")";
            item(levels,TransparencyMenu+i,caption,transparency==i*10);
        }
        submenu(levels,Text::Transparency);
        HMENU blurs=CreatePopupMenu();
        item(blurs,ThemeLook,tr(Text::ThemeDefault),!custom);
        AppendMenuW(blurs,MF_SEPARATOR,0,nullptr);
        item(blurs,BlurOff,tr(Text::Off),custom && !blur);
        item(blurs,BlurOn,tr(Text::On),custom && blur);
        submenu(blurs,Text::Blur);
        }
        sep();
        add(Pin,locked(LockPlace)?Text::Unpin:Text::Pin,L"Ctrl+L",locked(LockPlace));
        HMENU pins=CreatePopupMenu();
        item(pins,PinPosition,tr(Text::PinPosition),locked(LockMove));
        item(pins,PinSize,tr(Text::PinSize),locked(LockSize));
        item(pins,LockEditing,tr(Text::LockEditing),locked(LockEdit));
        if(board && board->widgets.size()>1) {
            AppendMenuW(pins,MF_SEPARATOR,0,nullptr);
            item(pins,PinAll,tr(board->allPinned()?Text::UnpinAll:Text::PinAll)+wstring(L"\tCtrl+Shift+L"),false);
        }
        submenu(pins,Text::PinOptions);
        if(locked(LockEdit)) for(UINT id:{Choose,Rename,RemoveWidget}) EnableMenuItem(m,id,MF_BYCOMMAND|MF_GRAYED);
        add(Desktop,Text::DesktopMode,L"",mode==Desktop);
        add(Floating,Text::NormalWindow,L"",mode==Floating);add(Top,Text::AlwaysOnTop,L"",mode==Top);sep();
        if(board && !board->ini.empty()) add(Settings,Text::SettingsMenu,L"Ctrl+,");
        add(Quit,Text::Quit,L"Alt+F4");
        SetForegroundWindow(h);
        int id=TrackPopupMenu(m,TPM_RETURNCMD|TPM_RIGHTBUTTON|TPM_NONOTIFY|(rightToLeft()?TPM_LAYOUTRTL:0),pt.x,pt.y,0,h,nullptr);
        DestroyMenu(m);PostMessageW(h,WM_NULL,0,0);
        if(id) execute(id);
    }
    LRESULT handle(UINT msg,WPARAM wp,LPARAM lp) {
        POINT p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
        LRESULT result=0;
        if(activeMenu && activeMenu->handle(msg,wp,lp,result)) return result;
        if(!owner && taskbar && msg==taskbar){addTray();position();return 0;}
        switch(msg) {
        case WM_CREATE: {
            dpi=GetDpiForWindow(h); fonts();
            int round=2;
            DwmSetWindowAttribute(h,33,&round,sizeof(round));
            applySurface();
            if(!owner) enableDrop();
            if(note) {busy=false;return 0;}
            if(photo) {busy=false;loadPhoto();return 0;}
            directory.start(h);icons.start(h);sizer.start(h,FolderSized);
            navigate(path,false);return 0;
        }
        case DesktopOrderChanged:
            if(board) board->checkDesktop();
            return 0;
        case WM_TIMER:
            if(wp==MonitorTimer && board) {
                // Wait until a widget that is being moved has been dropped.
                for(const Panel* panel:board->all()) if(panel->moving) return 0;
                KillTimer(h,MonitorTimer);
                board->monitorsChanged();
                return 0;
            }
            if(wp==NoteTimer) {KillTimer(h,NoteTimer);save();return 0;}
            if(wp==DesktopFallbackTimer && board) board->checkDesktop();
            if(rootPanel()->activeMenu) return 0;
            if(wp==BandTimer && banding) scrollBand();
            if(wp==HoverTimer) openChild();
            if(wp==SizeTimer) requestSizes();
            if(wp==LeaveTimer) checkPointer();
            return 0;
        case OpenFlyoutItem:
            if(!pendingOpen.name.empty()) {
                Entry item=std::exchange(pendingOpen,Entry{});
                execute(Open,std::move(item.name),item.dir);
            }
            return 0;
        case PhotoReady: {
            std::unique_ptr<std::shared_ptr<PhotoImage>> image(reinterpret_cast<std::shared_ptr<PhotoImage>*>(lp));
            if(UINT(wp)==photoSerial) showPhoto(std::move(*image));
            return 0;
        }
        case AddRequest: execute(AddWidget);return 0;
        case TitleEdited:
            if(titleEdit && reinterpret_cast<HWND>(lp)==titleEdit) finishTitle(wp!=0);
            else if(noteEdit && reinterpret_cast<HWND>(lp)==noteEdit) finishNote();
            return 0;
        case WM_COMMAND:
            // Save shortly after typing pauses, so that nothing is lost.
            if(HIWORD(wp)==EN_CHANGE && noteEdit && reinterpret_cast<HWND>(lp)==noteEdit) {
                readNote();
                SetTimer(h,NoteTimer,800,nullptr);
            }
            return 0;
        case WM_CTLCOLOREDIT: {
            HDC dc=reinterpret_cast<HDC>(wp);
            SetTextColor(dc,colors().text);SetBkColor(dc,colors().base);
            SetDCBrushColor(dc,colors().base);
            return reinterpret_cast<LRESULT>(GetStockObject(DC_BRUSH));
        }
        case WM_WINDOWPOSCHANGING:
            if(mode==Desktop) {
                // Activation must keep the widget where it is. After Win+D
                // HWND_BOTTOM can be underneath Explorer's desktop itself.
                auto pos=reinterpret_cast<WINDOWPOS*>(lp);
                pos->flags|=SWP_NOZORDER;
            }
            break;
        case WM_SYSCOMMAND:
            if((wp&0xfff0)==SC_MOVE && locked(LockMove)) return 0;
            if((wp&0xfff0)==SC_SIZE && locked(LockSize)) return 0;
            if((wp&0xfff0)==SC_MAXIMIZE && (locks&LockPlace)) return 0;
            if(mode==Desktop && ((wp&0xfff0)==SC_MINIMIZE || (wp&0xfff0)==SC_MAXIMIZE))return 0;
            break;
        case WM_SIZE:
            if(wp!=SIZE_MINIMIZED) {width=LOWORD(lp);height=HIWORD(lp);measureNote();setScroll(scroll);}
            return 0;
        case WM_DISPLAYCHANGE:
            if(!owner && board && !board->temporary) {
                board->settling=true;
                // Several changes can follow each other. Act once, after the last.
                if(!board->widgets.empty() && board->widgets.front().get()==this) SetTimer(h,MonitorTimer,700,nullptr);
            }
            break;
        case WM_DPICHANGED: {
            if(original) return 0; // copies have their own scale
            dpi=HIWORD(wp);fonts();measureNote();
            RECT r=*(RECT*)lp;
            SetWindowPos(h,nullptr,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_NOZORDER|SWP_NOACTIVATE);
            paintAgain();return 0;
        }
        case WM_GETMINMAXINFO: {
            if(owner) break;
            auto info=(MINMAXINFO*)lp;
            info->ptMinTrackSize={u(minWidth()),u(minHeight())};return 0;
        }
        case WM_NCCALCSIZE:return 0;
        case WM_NCACTIVATE:return TRUE;
        case WM_NCHITTEST: {
            if(owner) return HTCLIENT;
            ScreenToClient(h,&p);
            if(photo && !locked(LockSize)) {
                // The paper's edge is inside the window, so widen the handles.
                const RECT paper=photoLayout().paper;
                bool west=p.x<paper.left+u(4),east=p.x>=paper.right-u(4),south=p.y>=paper.bottom-u(4);
                if(south) return west?HTBOTTOMLEFT:east?HTBOTTOMRIGHT:HTBOTTOM;
                return west?HTLEFT:east?HTRIGHT:HTCLIENT;
            }
            if(!locked(LockSize)) {
                bool l=p.x<u(5),r=p.x>=width-u(5),t=p.y<u(5),b=p.y>=height-u(5);
                if(p.x>=width-u(16)&&p.y>=height-u(16))return HTBOTTOMRIGHT;
                if(t)return l?HTTOPLEFT:r?HTTOPRIGHT:HTTOP;
                if(b)return l?HTBOTTOMLEFT:r?HTBOTTOMRIGHT:HTBOTTOM;
                if(l||r)return l?HTLEFT:HTRIGHT;
            }
            if(!photo&&!locked(LockMove)&&p.y<top()&&control(p)<0&&!onTitle(p))return HTCAPTION;
            return HTCLIENT;
        }
        case WM_ENTERSIZEMOVE:
            closeChild();
            moving=false;
            GetWindowRect(h,&moveOrigin);
            return 0;
        case WM_MOVING:
            moving=true;
            previewMove(*reinterpret_cast<RECT*>(lp));
            break;
        case WM_SIZING:
            if(!freeMove()) {
                snap(*reinterpret_cast<RECT*>(lp),wp);
                return TRUE;
            }
            break;
        case WM_EXITSIZEMOVE:finishMove();if(board) board->moved(this);save();return 0;
        case WM_DWMCOMPOSITIONCHANGED:
            applySurface();paintAgain();return 0;
        case WM_ERASEBKGND:return 1;
        case WM_PRINTCLIENT:renderWindow((HDC)wp,false);return 0;
        case WM_PAINT: {
            PAINTSTRUCT ps{};HDC dc=BeginPaint(h,&ps);
            renderWindow(dc,true);
            EndPaint(h,&ps);return 0;
        }
        case Updated:
            if(!rootPanel()->activeMenu) update();
            return 0;
        case Icons:paintAgain();return 0;
        case FolderSized:takeSizes();return 0;
        case WM_LBUTTONDOWN: {
            closeChild();
            if(owner && !(limit() && p.x>=width-u(14) && p.y>=top() && p.y<bottom())) {
                chooseChild(p);return 0;
            }
            if(!owner) SetFocus(h);
            if(onTitle(p) || (photo && control(p)<0)) {
                // Decide on release or after a small movement: rename or drag.
                titlePress=true;pressPoint=p;SetCapture(h);
                return 0;
            }
            int id=control(p);
            if(id==Menu){POINT pt{width-u(44),u(44)};ClientToScreen(h,&pt);popup(pt);}
            else if(id>0)execute(id);
            else if(limit() && p.x>=width-u(14) && p.y>=top() && p.y<bottom()) {
                RECT r=thumb();
                if(p.y>=r.top && p.y<r.bottom) {dragScroll=true;grab=p.y-r.top;SetCapture(h);}
                else setScroll(scroll+(p.y<r.top?-view():view()));
            } else if(onNote(p)) editNote(&p);
            else if(folder()) pressItem(p,(wp&MK_CONTROL)!=0,(wp&MK_SHIFT)!=0);
            return 0;
        }
        case WM_LBUTTONDBLCLK:
            if(photo && photoImage && !onTitle(p) && control(p)<0) {execute(Open);return 0;}
            if(control(p)>=ColumnMenu) {execute(control(p));return 0;}
            if(owner || !folder() || hit(p)<0) return 0;
            // Quick clicks with Ctrl or Shift, or on a check box, keep changing the selection.
            if((wp&(MK_CONTROL|MK_SHIFT)) || onTick(p)) pressItem(p,(wp&MK_CONTROL)!=0,(wp&MK_SHIFT)!=0);
            else if(picked.count(hit(p))) execute(Open);
            return 0;
        case WM_SETCURSOR: {
            POINT cursor{};
            GetCursorPos(&cursor);ScreenToClient(h,&cursor);
            if(LOWORD(lp)==HTCLIENT && (onTitle(cursor) || onNote(cursor))) {SetCursor(LoadCursorW(nullptr,IDC_IBEAM));return TRUE;}
            break;
        }
        case WM_LBUTTONUP:
            if(titlePress) {
                titlePress=false;ReleaseCapture();
                if(onTitle(pressPoint)) editTitle();
                else if(photo && !photoImage && !photoBusy) execute(Choose);
                return 0;
            }
            if(itemPress) releaseItem();
            if(banding) {endBand();ReleaseCapture();}
            if(dragScroll){dragScroll=false;ReleaseCapture();}return 0;
        case WM_CAPTURECHANGED:endBand();dragScroll=titlePress=itemPress=false;return 0;
        case WM_MOUSEMOVE: {
            if(titlePress) {
                if(std::abs(p.x-pressPoint.x)<=GetSystemMetrics(SM_CXDRAG) &&
                   std::abs(p.y-pressPoint.y)<=GetSystemMetrics(SM_CYDRAG)) return 0;
                titlePress=false;ReleaseCapture();
                if(locked(LockMove)) return 0;
                POINT start=pressPoint;
                ClientToScreen(h,&start);
                SendMessageW(h,WM_NCLBUTTONDOWN,HTCAPTION,MAKELPARAM(start.x,start.y));
                return 0;
            }
            if(itemPress) {
                if(std::abs(p.x-pressPoint.x)<=GetSystemMetrics(SM_CXDRAG) &&
                   std::abs(p.y-pressPoint.y)<=GetSystemMetrics(SM_CYDRAG)) return 0;
                itemPress=false;ReleaseCapture();
                if(picked.count(hit(pressPoint))) dragPicked();
                return 0;
            }
            if(banding) {moveBand(p);return 0;}
            if(dragScroll) {
                RECT r=thumb();
                setScroll(MulDiv(p.y-top()-grab,limit(),std::max(1,view()-int(r.bottom-r.top))));return 0;
            }
            if(!tracking) {
                TRACKMOUSEEVENT ev{sizeof ev,TME_LEAVE,h,0};TrackMouseEvent(&ev);tracking=true;
                if(!busy) requestSizes(true);
                if(photo) paintAgain();
            }
            int item=hit(p),btn=control(p);
            const bool overTick=onTick(p);
            if(item!=hover || overTick!=tickHover) {
                leaveSince=0;
                KillTimer(h,HoverTimer);
                if(item>=0 && model.files[item].dir && item!=expanded && !overTick && !(wp&MK_LBUTTON))
                    SetTimer(h,HoverTimer,owner?300:400,nullptr);
            }
            if(hover!=item||button!=btn||tickHover!=overTick){hover=item;button=btn;tickHover=overTick;paintAgain();}
            return 0;
        }
        case WM_MOUSELEAVE:
            KillTimer(h,HoverTimer);
            tracking=tickHover=false;hover=button=-1;paintAgain();return 0;
        case WM_MOUSEWHEEL:
            if(rootPanel()->activeMenu) return 0;
            if(!owner && (GET_KEYSTATE_WPARAM(wp)&MK_CONTROL)) {
                int step=GET_WHEEL_DELTA_WPARAM(wp)>0?1:-1;
                execute(SizeMenu+std::clamp(sizeIndex()+step,0,LastSize));
                return 0;
            }
            setScroll(scroll-MulDiv(GET_WHEEL_DELTA_WPARAM(wp),row()*(compact?3:1),WHEEL_DELTA));return 0;
        case ShowShellMenu:showShellMenu(p);return 0;
        case WM_CONTEXTMENU: {
            if(owner) {requestShellMenu(p);return 0;}
            if(p.x==-1 && p.y==-1 && sel>=0) {
                reveal();
                RECT r=box(sel);
                p={(r.left+r.right)/2,(r.top+r.bottom)/2};
                ClientToScreen(h,&p);
            }
            // Files and folders get the Windows menu, the rest the widget's own.
            POINT over=p;
            ScreenToClient(h,&over);
            if(!(p.x==-1 && p.y==-1) && hit(over)>=0) {requestShellMenu(p);return 0;}
            if(p.x==-1 && p.y==-1) {p={u(32),u(54)};ClientToScreen(h,&p);popup(p);}
            else {POINT local=p;ScreenToClient(h,&local);pickOnly(hit(local));popup(p);}
            return 0;
        }
        case WM_SYSKEYDOWN:
            if(wp==VK_UP){execute(Up);return 0;}
            if(wp==VK_HOME){execute(GoHome);return 0;}
            if(wp==VK_LEFT){execute(Back);return 0;}break;
        case WM_KEYDOWN: {
            if(GetKeyState(VK_CONTROL)&0x8000) {
                if(wp=='N')execute(GetKeyState(VK_SHIFT)&0x8000?AddNote:AddWidget);
                if(wp=='P' && (GetKeyState(VK_SHIFT)&0x8000))execute(AddPhoto);
                if(wp=='L')execute(GetKeyState(VK_SHIFT)&0x8000?PinAll:Pin);
                if(wp==VK_OEM_COMMA)execute(Settings);
                if(wp=='O')execute(Choose);
                if(wp=='E')execute(Explorer);
                if(wp=='C')execute(Copy);
                if(wp=='A')execute(SelectAll);
                return 0;
            }
            const bool extend=(GetKeyState(VK_SHIFT)&0x8000)!=0;
            switch(wp) {
            case VK_F5:execute(Refresh);break;
            case VK_F2:execute(Rename);break;
            case VK_RETURN:execute(Open);break;
            case VK_BACK:execute(Back);break;
            case VK_ESCAPE:closeChild();if(banding) ReleaseCapture();pickOnly(-1);break;
            case VK_LEFT:focus(sel-1,extend);break;
            case VK_RIGHT:focus(sel+1,extend);break;
            case VK_UP:focus(sel-cols(),extend);break;
            case VK_DOWN:focus(sel<0?0:sel+cols(),extend);break;
            case VK_HOME:focus(0,extend);break;
            case VK_END:focus(count()-1,extend);break;
            case VK_PRIOR:focus(sel-std::max(1,view()/row())*cols(),extend);break;
            case VK_NEXT:focus(sel+std::max(1,view()/row())*cols(),extend);break;
            }
            return 0;
        }
        case Tray:
            if(lp==WM_RBUTTONUP||lp==WM_LBUTTONUP) {
                POINT pt;GetCursorPos(&pt);
                if(!parked && (IsIconic(h)||!IsWindowVisible(h))) ShowWindow(h,SW_SHOWNOACTIVATE);
                popup(pt);
            }
            return 0;
        case WM_QUERYENDSESSION:save();return TRUE;
        case WM_CLOSE:
            if(owner) {ShowWindow(h,SW_HIDE);return 0;}
            if(board) PostQuitMessage(0);
            else DestroyWindow(h);
            return 0;
        case WM_DESTROY:
            disableDrop();
            titleEdit=noteEdit=nullptr;
            KillTimer(h,NoteTimer);
            closeChild();
            KillTimer(h,DesktopFallbackTimer);
            if(trayAdded)Shell_NotifyIconW(NIM_DELETE,&nid);
            return 0;
        }
        return DefWindowProcW(h,msg,wp,lp);
    }
    static LRESULT CALLBACK proc(HWND window,UINT msg,WPARAM wp,LPARAM lp) {
        auto self=(Panel*)GetWindowLongPtrW(window,GWLP_USERDATA);
        if(msg==WM_NCCREATE) {
            self=(Panel*)((CREATESTRUCTW*)lp)->lpCreateParams;self->h=window;
            SetWindowLongPtrW(window,GWLP_USERDATA,(LONG_PTR)self);
        }
        return self?self->handle(msg,wp,lp):DefWindowProcW(window,msg,wp,lp);
    }
};

#include "monitors.h"
#include "settings.h"
#include "dragdrop.h"

wstring sectionName(size_t index) {
    return index==0?L"Panel":L"Panel"+std::to_wstring(index+1);
}

bool Board::allPinned() const {
    return std::all_of(widgets.begin(),widgets.end(),[](const auto& p){return p->locked(Panel::LockPlace);});
}

bool Board::createNote(HWND source) {
    if(!create(L"",false,source,Kind::Note)) return false;
    Panel* added=widgets.back().get();
    wstring on;
    for(auto& p:mirrors) if(p->h==source) on=p->mirrorOn;
    saveLayout();
    // Write on the monitor where the note was asked for.
    for(auto& p:mirrors) if(p->original==added && p->mirrorOn==on) added=p.get();
    added->editNote();
    return true;
}

bool Board::create(const wstring& folder,bool restore,HWND source,Kind kind) {
    for(auto& p:mirrors) if(p->h==source) source=p->original->h;
    auto widget=std::make_unique<Panel>();
    Panel& p=*widget;
    p.board=this;
    p.temporary=temporary;
    p.listSizes=listSizes;p.gridSizes=gridSizes;
    p.section=sectionName(widgets.size());
    p.path=folder;
    if(kind==Kind::Folder) p.home=folder;
    p.note=kind==Kind::Note;
    p.photo=p.fitPhoto=kind==Kind::Photo;
    if(p.note) p.theme=Classic;
    // Neighbouring photos lean in different directions.
    if(p.photo) p.photoTilt=widgets.size()%2?18:-22;
    if(restore) p.load();
    else if(source) {
        for(const auto& existing:widgets)
            if(existing->h==source) p.inheritLook(*existing);
    }
    if(p.path.empty() && p.folder()) return false;
    p.dpi=GetDpiForSystem();
    RECT work{};
    auto monitor=MonitorFromWindow(source,MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO info{sizeof info};
    if(GetMonitorInfoW(monitor,&info)) work=info.rcWork;
    else SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
    if(mirror && !temporary && !widgets.empty()) {
        const auto list=monitors();
        if(!list.empty()) work=mainMonitor(list).work;
    }
    int gap=p.u(WidgetGap);
    int w=p.u(p.photo?PhotoSize:p.note?NoteSize:464),ht=p.u(p.photo?PhotoSize:p.note?NoteSize:373);
    int x=work.right-w-gap,y=work.top+gap;
    if(restore) {
        w=std::max(p.u(p.minWidth()),p.get(L"W",w));
        ht=std::max(p.u(p.minHeight()),p.get(L"H",ht));
        x=p.get(L"X",work.right-w-gap);y=p.get(L"Y",work.top+gap);
        RECT area{x,y,x+w,y+ht};
        if(GetMonitorInfoW(MonitorFromRect(&area,MONITOR_DEFAULTTONEAREST),&info)) work=info.rcWork;
    } else {
        // Try the same alignment lines used for dragging, including rows
        // and columns that the user has positioned away from the margins.
        vector<RECT> occupied;
        vector<int> columns{x},rows{y};
        for(auto& existing:widgets) {
            RECT r{},intersection{};
            if(IsIconic(existing->h) || !GetWindowRect(existing->h,&r) ||
               !IntersectRect(&intersection,&r,&work)) continue;
            columns.insert(columns.end(),{int(r.left),int(r.right)-w,int(r.left)-gap-w,int(r.right)+gap});
            rows.insert(rows.end(),{int(r.top),int(r.bottom)-ht,int(r.top)-gap-ht,int(r.bottom)+gap});
            InflateRect(&r,gap,gap);
            occupied.push_back(r);
        }
        std::sort(columns.rbegin(),columns.rend());
        std::sort(rows.begin(),rows.end());
        bool found=false;
        for(int top:rows) {
            if(top<work.top || top+ht>work.bottom) continue;
            for(int left:columns) {
                if(left<work.left || left+w>work.right) continue;
                RECT candidate{left,top,left+w,top+ht},overlap{};
                if(std::none_of(occupied.begin(),occupied.end(),[&](const RECT& r) {
                    return IntersectRect(&overlap,&candidate,&r)!=FALSE;
                })) {
                    x=left;y=top;found=true;break;
                }
            }
            if(found) break;
        }
        if(!found) {
            int offset=p.u(36)*int(widgets.size()%8);
            x-=offset;y+=offset;
        }
    }
    w=std::min(w,int(work.right-work.left));ht=std::min(ht,int(work.bottom-work.top));
    x=std::clamp(x,int(work.left),int(work.right)-w);y=std::clamp(y,int(work.top),int(work.bottom)-ht);
    if(!CreateWindowExW(WS_EX_TOOLWINDOW,ClassName,AppName,WS_POPUP|WS_THICKFRAME,
        x,y,w,ht,nullptr,nullptr,GetModuleHandleW(nullptr),&p)) return false;
    if(restore && !ini.empty()) p.loadPlace();
    if(!p.place.monitor.empty()) p.restorePlace();
    else {
        RECT r{};
        GetWindowRect(p.h,&r);
        p.rememberPlace(r);
    }
    widgets.push_back(std::move(widget));
    p.position();
    if(!hidden) ShowWindow(p.h,SW_SHOWNOACTIVATE);
    return true;
}

void Board::saveLayout() {
    if(ini.empty()) return;
    for(size_t i=0;i<widgets.size();++i) {
        widgets[i]->section=sectionName(i);
        widgets[i]->save();
    }
    WritePrivateProfileStringW(L"Board",L"Count",std::to_wstring(widgets.size()).c_str(),ini.c_str());
    updateMirrors();
}

void Board::remove(Panel* panel) {
    if(panel->original) panel=panel->original;
    if(widgets.size()<=1) return;
    auto it=std::find_if(widgets.begin(),widgets.end(),[&](const auto& p){return p.get()==panel;});
    if(it==widgets.end()) return;
    bool primary=it==widgets.begin();
    dropMirrors(panel);
    DestroyWindow(panel->h);
    // Keep the window procedure's object alive until its message returns.
    retired.push_back(std::move(*it));
    widgets.erase(it);
    if(primary) attachPrimary();
    if(primary && settling) SetTimer(widgets.front()->h,MonitorTimer,700,nullptr);
    saveLayout();
    if(!ini.empty()) WritePrivateProfileStringW(sectionName(widgets.size()).c_str(),nullptr,nullptr,ini.c_str());
}

void Board::attachPrimary() {
    if(hidden) return;
    widgets.front()->addTray();
    eventTarget=widgets.front()->h;
    if(!orderHook) SetTimer(eventTarget,DesktopFallbackTimer,50,nullptr);
}

void Board::checkDesktop() {
    if(hidden) return;
    const auto shown=all();
    for(Panel* widget:shown) {
        if(widget->mode==Desktop && !widget->parked && (IsIconic(widget->h) || !IsWindowVisible(widget->h)))
            ShowWindow(widget->h,SW_SHOWNOACTIVATE);
    }
    HWND list=desktopIcons();
    HWND desktop=list?GetAncestor(list,GA_ROOT):GetShellWindow();
    if(!desktop) return;
    // Explorer raises the wallpaper on Win+D. Collect only the widgets it
    // covered, in their existing order, and move the whole group in one frame.
    vector<Panel*> covered;
    for(HWND below=GetWindow(desktop,GW_HWNDNEXT);below;below=GetWindow(below,GW_HWNDNEXT)) {
        for(Panel* widget:shown) {
            if(widget->h==below && widget->mode==Desktop) covered.push_back(widget);
        }
    }
    if(covered.empty()) return;
    HWND anchor=GetWindow(desktop,GW_HWNDPREV);
    if(anchor && (GetWindowLongPtrW(anchor,GWL_EXSTYLE)&WS_EX_TOPMOST)) anchor=HWND_TOP;
    HWND after=anchor;
    HDWP batch=BeginDeferWindowPos(int(covered.size()));
    for(Panel* widget:covered) {
        if(!batch) break;
        batch=DeferWindowPos(batch,widget->h,after,0,0,0,0,
            SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOSENDCHANGING);
        after=widget->h;
    }
    if(batch && EndDeferWindowPos(batch)) return;
    for(Panel* widget:covered) {
        widget->placeAfter(anchor);
        anchor=widget->h;
    }
}

int Board::run(HINSTANCE instance,int show,int argc,LPWSTR* argv) {
    WNDCLASSW wc{};
    wc.style=CS_DBLCLKS;wc.hInstance=instance;wc.lpfnWndProc=Panel::proc;wc.lpszClassName=ClassName;
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    wc.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(AppIcon));
    if(!RegisterClassW(&wc))return 1;
    temporary=argv && argc>=2;
    selectLanguage(savedLanguage(join(known(FOLDERID_LocalAppData),L"WinFolderView\\panel.ini")));
    hidden=temporary && show==SW_HIDE;
    HANDLE single=nullptr;
    if(temporary) {
        for(int i=1;i<argc;++i) {
            wchar_t full[32768]{};
            DWORD len=GetFullPathNameW(argv[i],32768,full,nullptr);
            if(!len || len>=32768) continue;
            wstring path=full;
            if(!PathIsRootW(full) && path.back()==L'\\') path.pop_back();
            create(path);
        }
    } else {
        single=CreateMutexW(nullptr,FALSE,L"Local\\WinFolderView.Board");
        if(single && GetLastError()==ERROR_ALREADY_EXISTS) {
            HWND existing=FindWindowW(ClassName,AppName);
            if(existing) PostMessageW(existing,AddRequest,0,0);
            CloseHandle(single);
            return 0;
        }
        // Under its old name the program would overwrite the same widgets on
        // the desktop, and its settings are only complete after it exits.
        if(HANDLE previous=OpenMutexW(SYNCHRONIZE,FALSE,L"Local\\KlasorPano.Board")) {
            CloseHandle(previous);
            MessageBoxW(nullptr,L"Klasör Pano’nun eski sürümü hâlâ açık.\n\n"
                L"Önce üç nokta menüsünden “Tüm widget’ları kapat”ı seçin, sonra WinFolderView’i yeniden açın.",
                AppName,MB_ICONINFORMATION|MB_SETFOREGROUND);
            if(single) CloseHandle(single);
            return 0;
        }
        auto dir=known(FOLDERID_LocalAppData);
        if(!dir.empty()) {
            const wstring previous=join(dir,L"KlasorPano\\panel.ini");
            dir=join(dir,L"WinFolderView");
            CreateDirectoryW(dir.c_str(),nullptr);
            ini=join(dir,L"panel.ini");
            importSettings(previous,ini);
            Startup::importPrevious();
            HANDLE f=CreateFileW(ini.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
            if(f!=INVALID_HANDLE_VALUE) {
                WORD bom=0xfeff;DWORD written;
                WriteFile(f,&bom,2,&written,nullptr);CloseHandle(f);
            }
        }
        loadGeneral();
        int count=ini.empty()?1:int(GetPrivateProfileIntW(L"Board",L"Count",1,ini.c_str()));
        for(int i=0;i<std::max(1,count);++i) {
            if(!create(L"",true)) break;
        }
    }
    if(widgets.empty()) {
        if(single) CloseHandle(single);
        return 2;
    }
    if(!temporary) updateMirrors();
    if(!hidden) {
        orderHook=SetWinEventHook(EVENT_OBJECT_REORDER,EVENT_OBJECT_REORDER,nullptr,onReorder,
                                  0,0,WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS);
        attachPrimary();
        checkDesktop();
    }
    if(!hidden && hideIcons && !applyDesktopIcons())
        notify(widgets.front()->h,Text::GuardFailed,AppName);
    MSG msg{};
    while(GetMessageW(&msg,nullptr,0,0)>0) {
        if(!settings || !settings->h || !IsDialogMessageW(settings->h,&msg)) {
            TranslateMessage(&msg);DispatchMessageW(&msg);
        }
        retired.clear();
    }
    eventTarget=nullptr;
    if(orderHook) UnhookWinEvent(orderHook);
    saveLayout();
    settings.reset();
    if(guardStop) {CloseHandle(guardStop);guardStop=nullptr;}
    dropMirrors();
    retired.clear();
    for(auto& widget:widgets) DestroyWindow(widget->h);
    widgets.clear();
    if(single) CloseHandle(single);
    return 0;
}

int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR,int show) {
    int argc=0;
    LPWSTR* argv=CommandLineToArgvW(GetCommandLineW(),&argc);
    if(argv && argc==3 && !wcscmp(argv[1],L"--desktop-icons-guard")) {
        DWORD pid=wcstoul(argv[2],nullptr,10);
        LocalFree(argv);
        return pid?guardDesktopIcons(pid):1;
    }
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    HRESULT hr=OleInitialize(nullptr);
    INITCOMMONCONTROLSEX cc{sizeof cc,ICC_STANDARD_CLASSES};InitCommonControlsEx(&cc);
    int result=Board{}.run(instance,show,argc,argv);
    LocalFree(argv);
    if(SUCCEEDED(hr))OleUninitialize();
    return result;
}

