#pragma once
// Included by main.cpp after Board and Panel. Keeps widgets on their monitors
// and shows copies of the main monitor's widgets on the others.

vector<Monitor> Board::monitors() const {
    if(!testMonitors.empty()) return testMonitors;
    vector<Monitor> result;
    EnumDisplayMonitors(nullptr,nullptr,[](HMONITOR handle,HDC,LPRECT,LPARAM data)->BOOL {
        MONITORINFOEXW info{};
        info.cbSize=sizeof info;
        if(!GetMonitorInfoW(handle,&info)) return TRUE;
        // The interface name stays with the screen. The short name can change.
        DISPLAY_DEVICEW device{};
        device.cb=sizeof device;
        const bool named=EnumDisplayDevicesW(info.szDevice,0,&device,EDD_GET_DEVICE_INTERFACE_NAME) && *device.DeviceID;
        reinterpret_cast<vector<Monitor>*>(data)->push_back({named?device.DeviceID:info.szDevice,
            info.rcMonitor,info.rcWork,(info.dwFlags&MONITORINFOF_PRIMARY)!=0});
        return TRUE;
    },reinterpret_cast<LPARAM>(&result));
    std::stable_sort(result.begin(),result.end(),[](const Monitor& a,const Monitor& b) {return a.primary>b.primary;});
    return result;
}
// The primary monitor comes first in the list.
const Monitor* findMonitor(const vector<Monitor>& list,const wstring& id) {
    for(const auto& m:list) if(m.id==id) return &m;
    return nullptr;
}
const Monitor* monitorAt(const vector<Monitor>& list,const RECT& r) {
    const Monitor* best=list.empty()?nullptr:&list.front();
    LONGLONG most=0;
    for(const auto& m:list) {
        RECT common{};
        if(!IntersectRect(&common,&r,&m.area)) continue;
        const LONGLONG size=LONGLONG(common.right-common.left)*(common.bottom-common.top);
        if(size>most) {most=size;best=&m;}
    }
    return best;
}
RECT keepInside(RECT r,const RECT& work) {
    const int w=std::min(r.right-r.left,work.right-work.left),ht=std::min(r.bottom-r.top,work.bottom-work.top);
    r.left=std::clamp(r.left,work.left,work.right-w);r.top=std::clamp(r.top,work.top,work.bottom-ht);
    r.right=r.left+w;r.bottom=r.top+ht;
    return r;
}

void Panel::moveTo(const RECT& r) {
    RECT now{};
    GetWindowRect(h,&now);
    if(!EqualRect(&now,&r))
        SetWindowPos(h,nullptr,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_NOZORDER|SWP_NOACTIVATE);
}
void Panel::rememberPlace(const RECT& r) {
    const auto list=board->monitors();
    const Monitor* m=monitorAt(list,r);
    if(!m) return;
    place={m->id,r.left-m->area.left,r.top-m->area.top,r.right-r.left,r.bottom-r.top,dpi};
}
void Panel::loadPlace() {
    wchar_t id[512]{};
    GetPrivateProfileStringW(section.c_str(),L"Monitor",L"",id,512,board->ini.c_str());
    place={id,get(L"MonitorX",0),get(L"MonitorY",0),get(L"MonitorW",0),get(L"MonitorH",0),get(L"MonitorDpi",96)};
    if(place.w<=0 || place.h<=0 || place.dpi<=0) place={};
}
// Goes to the remembered place. While its monitor is missing or too small, the
// widget stays at the nearest visible place, and the remembered one is kept.
void Panel::restorePlace() {
    const auto list=board->monitors();
    if(place.monitor.empty() || list.empty()) return;
    const Monitor* own=findMonitor(list,place.monitor);
    const Monitor& m=own?*own:list.front();
    const int x=m.area.left+place.x,y=m.area.top+place.y;
    moveTo(keepInside({x,y,x+place.w,y+place.h},m.work));
    // The move can change the DPI, and with it the size.
    if(const int now=int(GetDpiForWindow(h));now!=dpi) {dpi=now;fonts();measureNote();}
    const RECT wanted{x,y,x+MulDiv(place.w,dpi,place.dpi),y+MulDiv(place.h,dpi,place.dpi)};
    const RECT visible=keepInside(wanted,m.work);
    moveTo(visible);
    displaced=!own || !EqualRect(&wanted,&visible);
}

// Everything that a widget shares with its copies.
void Panel::copyFields(const Panel& from) {
    note=from.note;photo=from.photo;
    noteColor=from.noteColor;photoTilt=from.photoTilt;
    theme=from.theme;transparency=from.transparency;blur=from.blur;
    compact=from.compact;gridSize=from.gridSize;listSize=from.listSize;
    listSizes=from.listSizes;gridSizes=from.gridSizes;
    customTitle=from.customTitle;home=from.home;locks=from.locks;
}
void Panel::copyFrom(const Panel& from) {
    const bool look=theme!=from.theme || transparency!=from.transparency || blur!=from.blur || noteColor!=from.noteColor;
    const bool layout=compact!=from.compact || gridSize!=from.gridSize || listSize!=from.listSize ||
        listSizes!=from.listSizes || gridSizes!=from.gridSizes;
    const bool order=sortKey!=from.sortKey || sortDown!=from.sortDown;
    copyFields(from);
    if(look) applySurface();
    if(mode!=from.mode) {mode=from.mode;position();}
    if(note && !noteEdit && noteText!=from.noteText) {noteText=from.noteText;measureNote();setScroll(scroll);}
    if(path!=from.path) {
        sortKey=from.sortKey;sortDown=from.sortDown;
        if(photo) {path=from.path;loadPhoto();}
        else if(folder()) {navigate(from.path,false);history=from.history;}
    } else if(order) sortBy(from.sortKey,from.sortDown);
    if(layout || order) {requestSizes();setScroll(scroll);}
    paintAgain();
}

vector<Panel*> Board::all() const {
    vector<Panel*> result;
    for(const auto& p:widgets) result.push_back(p.get());
    for(const auto& p:mirrors) result.push_back(p.get());
    return result;
}
// Normally the primary monitor. Another one if that has no widgets of its own.
Monitor Board::mainMonitor(const vector<Monitor>& list) const {
    for(const auto& p:widgets) if(p->place.monitor==list.front().id) return list.front();
    const Monitor* m=widgets.empty()?nullptr:findMonitor(list,widgets.front()->place.monitor);
    return m?*m:list.front();
}
void Board::dropMirrors(const Panel* original) {
    // A copy may be handling a message at the moment, so only its window goes.
    for(size_t i=0;i<mirrors.size();) {
        if(original && mirrors[i]->original!=original) {++i;continue;}
        auto gone=std::move(mirrors[i]);
        mirrors.erase(mirrors.begin()+i);
        DestroyWindow(gone->h);
        retired.push_back(std::move(gone));
    }
}
void Board::updateMirrors() {
    if(syncing || widgets.empty()) return;
    const auto list=monitors();
    if(list.empty()) return;
    const bool active=mirror && !temporary;
    const Monitor main=mainMonitor(list);
    const bool found=findMonitor(list,widgets.front()->place.monitor)!=nullptr;
    auto shared=[&](const Panel& p) {
        // The whole layout may belong to a monitor that is not connected.
        return p.place.monitor==main.id || (!found && p.place.monitor==widgets.front()->place.monitor &&
            std::none_of(widgets.begin(),widgets.end(),[&](const auto& w){return w->place.monitor==main.id;}));
    };
    // The other monitors' own widgets wait until mirroring is turned off.
    for(auto& p:widgets) {
        const bool park=active && !shared(*p);
        if(park==p->parked) continue;
        p->parked=park;
        p->closeChild();
        if(park) ShowWindow(p->h,SW_HIDE);
        else if(!hidden) {ShowWindow(p->h,SW_SHOWNOACTIVATE);p->position();}
    }
    for(size_t i=0;i<mirrors.size();) {
        const Panel& p=*mirrors[i];
        if(active && !p.original->parked && p.mirrorOn!=main.id && findMonitor(list,p.mirrorOn)) {++i;continue;}
        auto gone=std::move(mirrors[i]);
        mirrors.erase(mirrors.begin()+i);
        DestroyWindow(gone->h);
        retired.push_back(std::move(gone));
    }
    if(!active) return;
    vector<Panel*> added;
    for(const auto& m:list) for(auto& source:widgets) {
        if(m.id==main.id || source->parked) continue;
        if(std::any_of(mirrors.begin(),mirrors.end(),[&](const auto& p){return p->original==source.get() && p->mirrorOn==m.id;})) continue;
        auto copy=std::make_unique<Panel>();
        Panel& p=*copy;
        p.board=this;p.original=source.get();p.mirrorOn=m.id;
        p.copyFields(*source);
        p.path=source->path;p.noteText=source->noteText;p.history=source->history;
        p.sortKey=source->sortKey;p.sortDown=source->sortDown;p.mode=source->mode;
        RECT r{};
        GetWindowRect(source->h,&r);
        r=keepInside({m.work.left,m.work.top,m.work.left+r.right-r.left,m.work.top+r.bottom-r.top},m.work);
        if(!CreateWindowExW(WS_EX_TOOLWINDOW,ClassName,AppName,WS_POPUP|WS_THICKFRAME,
            r.left,r.top,r.right-r.left,r.bottom-r.top,nullptr,nullptr,GetModuleHandleW(nullptr),&p)) continue;
        mirrors.push_back(std::move(copy));
        added.push_back(&p);
    }
    arrangeMirrors();
    for(Panel* p:added) {
        p->position();
        if(!hidden) ShowWindow(p->h,SW_SHOWNOACTIVATE);
    }
}
// Copies keep their margins and order. They get the usual size of their
// monitor, or as much less as it takes to keep them from overlapping.
void Board::arrangeMirrors() {
    if(mirrors.empty()) return;
    const auto list=monitors();
    const Monitor main=mainMonitor(list);
    const int mw=main.work.right-main.work.left,mh=main.work.bottom-main.work.top;
    for(const auto& m:list) {
        struct Item {Panel* panel;RECT from,to;};
        vector<Item> items;
        for(auto& p:mirrors) if(p->mirrorOn==m.id) {
            RECT r{};
            GetWindowRect(p->original->h,&r);
            items.push_back({p.get(),keepInside(r,main.work),{}});
        }
        if(items.empty()) continue;
        const int tw=m.work.right-m.work.left,th=m.work.bottom-m.work.top;
        const double usual=double(GetDpiForWindow(items[0].panel->h))/items[0].panel->original->dpi;
        const double least=std::min(usual,std::min(double(tw)/mw,double(th)/mh));
        double scale=usual;
        for(int step=0;step<=20;++step) {
            scale=usual-(usual-least)*step/20;
            bool fits=true;
            for(auto& item:items) {
                const RECT& r=item.from;
                const int w=r.right-r.left,ht=r.bottom-r.top,cw=int(w*scale),ch=int(ht*scale);
                if(cw>tw || ch>th) fits=false;
                const int x=m.work.left+(mw>w?MulDiv(r.left-main.work.left,std::max(0,tw-cw),mw-w):0);
                const int y=m.work.top+(mh>ht?MulDiv(r.top-main.work.top,std::max(0,th-ch),mh-ht):0);
                item.to={x,y,x+cw,y+ch};
            }
            for(size_t i=0;fits && i<items.size();++i) for(size_t j=0;j<i;++j) {
                RECT common{};
                if(!IntersectRect(&common,&items[i].from,&items[j].from) &&
                   IntersectRect(&common,&items[i].to,&items[j].to)) {fits=false;break;}
            }
            if(fits) break;
        }
        for(auto& item:items) {
            Panel& p=*item.panel;
            const int size=std::max(48,int(p.original->dpi*scale+0.5));
            if(size!=p.dpi) {p.dpi=size;p.fonts();}
            p.moveTo(item.to);
            p.measureNote();p.setScroll(p.scroll);
        }
    }
}
// A change in any copy goes to the original first, and from there to the rest.
void Board::syncFrom(Panel* changed) {
    if(syncing) return;
    if(changed->original) {
        syncing=true;
        changed->original->copyFrom(*changed);
        syncing=false;
        changed->original->save();
        return;
    }
    if(mirrors.empty()) return;
    syncing=true;
    for(auto& p:mirrors) if(p->original==changed) p->copyFrom(*changed);
    syncing=false;
    arrangeMirrors();
}
// While mirroring, a widget stays on its monitor, and moving a copy moves the
// original to the matching place.
void Board::moved(Panel* p) {
    RECT now{};
    GetWindowRect(p->h,&now);
    if(EqualRect(&now,&p->moveOrigin)) return;
    if(!p->original) {
        p->displaced=false;
        if(mirror && !temporary) {
            const auto list=monitors();
            if(!list.empty()) p->moveTo(keepInside(now,mainMonitor(list).work));
        }
        return;
    }
    const auto list=monitors();
    const Monitor* own=findMonitor(list,p->mirrorOn);
    if(!own) return;
    const RECT to=mainMonitor(list).work,from=own->work;
    RECT r{};
    GetWindowRect(p->original->h,&r);
    int w=r.right-r.left,ht=r.bottom-r.top;
    const int cw=now.right-now.left,ch=now.bottom-now.top;
    if(cw!=p->moveOrigin.right-p->moveOrigin.left) w=MulDiv(cw,p->original->dpi,p->dpi);
    if(ch!=p->moveOrigin.bottom-p->moveOrigin.top) ht=MulDiv(ch,p->original->dpi,p->dpi);
    now=keepInside(now,from);
    const int freeW=from.right-from.left-cw,freeH=from.bottom-from.top-ch;
    const int x=to.left+(freeW>0?MulDiv(now.left-from.left,std::max(0L,to.right-to.left-w),freeW):0);
    const int y=to.top+(freeH>0?MulDiv(now.top-from.top,std::max(0L,to.bottom-to.top-ht),freeH):0);
    p->original->displaced=false;
    p->original->moveTo(keepInside({x,y,x+w,y+ht},to));
}
void Board::monitorsChanged() {
    settling=false;
    for(auto& p:widgets) p->restorePlace();
    updateMirrors();
    checkDesktop();
}
void Board::setMirror(bool on) {
    mirror=on;
    updateMirrors();
}
