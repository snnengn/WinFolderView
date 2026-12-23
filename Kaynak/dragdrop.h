#pragma once
// Included by main.cpp after Panel. Windows' own folder objects carry out the
// file operations, so copying, moving and conflicts work as in File Explorer.

template<class T>
Microsoft::WRL::ComPtr<T> shellItemObject(HWND window,const wstring& path) {
    using Microsoft::WRL::ComPtr;
    ComPtr<T> result;
    ComPtr<IShellFolder> folder;
    PIDLIST_ABSOLUTE absolute=nullptr;
    PCUITEMID_CHILD item=nullptr;
    if(FAILED(SHParseDisplayName(path.c_str(),nullptr,&absolute,0,nullptr))) return result;
    if(SUCCEEDED(SHBindToParent(absolute,IID_PPV_ARGS(&folder),&item)))
        folder->GetUIObjectOf(window,1,&item,__uuidof(T),nullptr,reinterpret_cast<void**>(result.GetAddressOf()));
    CoTaskMemFree(absolute);
    return result;
}

inline Microsoft::WRL::ComPtr<IDropTarget> folderDropTarget(HWND window,const wstring& path) {
    using Microsoft::WRL::ComPtr;
    ComPtr<IDropTarget> result;
    ComPtr<IShellFolder> folder;
    PIDLIST_ABSOLUTE absolute=nullptr;
    if(FAILED(SHParseDisplayName(path.c_str(),nullptr,&absolute,0,nullptr))) return result;
    if(SUCCEEDED(SHBindToObject(nullptr,absolute,nullptr,IID_PPV_ARGS(&folder))))
        folder->CreateViewObject(window,IID_PPV_ARGS(&result));
    CoTaskMemFree(absolute);
    return result;
}

class PanelDropTarget final : public IDropTarget {
    LONG references=1;
    Panel* panel;
    Microsoft::WRL::ComPtr<IDataObject> data;
    Microsoft::WRL::ComPtr<IDropTarget> inner;
    Microsoft::WRL::ComPtr<IDropTargetHelper> image;
    wstring destination;
    vector<wstring> files;
    wstring text;
    ULONGLONG scrolled=0;

    void read() {
        files.clear();text.clear();
        STGMEDIUM medium{};
        FORMATETC format{CF_HDROP,nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};
        if(SUCCEEDED(data->GetData(&format,&medium))) {
            auto drop=static_cast<HDROP>(medium.hGlobal);
            UINT count=DragQueryFileW(drop,0xffffffff,nullptr,0);
            for(UINT i=0;i<count;++i) {
                wstring name(size_t(DragQueryFileW(drop,i,nullptr,0))+1,L'\0');
                name.resize(DragQueryFileW(drop,i,name.data(),UINT(name.size())));
                files.push_back(std::move(name));
            }
            ReleaseStgMedium(&medium);
        }
        format.cfFormat=CF_UNICODETEXT;
        if(panel->note && SUCCEEDED(data->GetData(&format,&medium))) {
            if(auto value=static_cast<const wchar_t*>(GlobalLock(medium.hGlobal))) {
                text.assign(value,wcsnlen(value,GlobalSize(medium.hGlobal)/sizeof(wchar_t)));
                GlobalUnlock(medium.hGlobal);
            }
            ReleaseStgMedium(&medium);
        }
    }
    static bool samePath(const wstring& a,const wstring& b) {
        return CompareStringOrdinal(a.c_str(),int(a.size()),b.c_str(),int(b.size()),TRUE)==CSTR_EQUAL;
    }
    // Dropping where the file already is does nothing, unless Ctrl asks for a copy.
    bool pointless(const wstring& folder,DWORD keys) const {
        for(const auto& file:files) {
            if(samePath(file,folder)) return true;
            if(folder.size()>file.size() && folder[file.size()]==L'\\' && samePath(file,folder.substr(0,file.size()))) return true;
            if(samePath(parent(file),folder) && !(keys&(MK_CONTROL|MK_ALT))) return true;
        }
        return false;
    }
    void leaveFolder() {
        if(inner) inner->DragLeave();
        inner.Reset();destination.clear();
    }
    void highlight(bool over,int item) {
        if(panel->dropping==over && panel->dropItem==item) return;
        panel->dropping=over;panel->dropItem=item;panel->paintAgain();
    }
    DWORD update(DWORD keys,POINTL at,DWORD allowed) {
        if(!panel || !data) return DROPEFFECT_NONE;
        POINT p{at.x,at.y};
        ScreenToClient(panel->h,&p);
        if(!panel->folder()) {
            bool useful=!panel->locked(Panel::LockEdit) &&
                (panel->photo?!files.empty() && PathMatchSpecW(files[0].c_str(),PhotoTypes):!text.empty());
            DWORD effect=!useful?DROPEFFECT_NONE:allowed&DROPEFFECT_COPY?DROPEFFECT_COPY:allowed&DROPEFFECT_LINK;
            highlight(effect!=0,-1);
            return effect;
        }
        if(panel->limit()>0 && GetTickCount64()-scrolled>120) {
            int step=p.y<panel->top()+panel->u(20)?-1:p.y>=panel->bottom()-panel->u(20)?1:0;
            if(step) {scrolled=GetTickCount64();panel->setScroll(panel->scroll+step*panel->row()/2);}
        }
        int item=panel->hit(p);
        if(item>=0 && !panel->model.files[item].dir) item=-1;
        const wstring wanted=item<0?panel->path:join(panel->path,panel->model.files[item].name);
        DWORD effect=allowed;
        if(!inner || wanted!=destination) {
            leaveFolder();
            destination=wanted;
            inner=folderDropTarget(panel->h,wanted);
            if(inner && FAILED(inner->DragEnter(data.Get(),keys,at,&effect))) inner.Reset();
            effect=allowed;
        }
        if(!inner || pointless(wanted,keys) || FAILED(inner->DragOver(keys,at,&effect))) effect=DROPEFFECT_NONE;
        highlight(effect!=DROPEFFECT_NONE,effect!=DROPEFFECT_NONE?item:-1);
        return effect;
    }
public:
    explicit PanelDropTarget(Panel* owner):panel(owner) {
        CoCreateInstance(CLSID_DragDropHelper,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&image));
    }
    virtual ~PanelDropTarget()=default;
    void detach() {leaveFolder();panel=nullptr;}
    STDMETHODIMP QueryInterface(REFIID id,void** result) override {
        if(!result) return E_POINTER;
        if(id!=IID_IUnknown && id!=IID_IDropTarget) {*result=nullptr;return E_NOINTERFACE;}
        *result=static_cast<IDropTarget*>(this);AddRef();
        return S_OK;
    }
    STDMETHODIMP_(ULONG) AddRef() override {return ULONG(InterlockedIncrement(&references));}
    STDMETHODIMP_(ULONG) Release() override {
        LONG left=InterlockedDecrement(&references);
        if(!left) delete this;
        return ULONG(left);
    }
    STDMETHODIMP DragEnter(IDataObject* object,DWORD keys,POINTL at,DWORD* effect) override {
        if(!panel) {*effect=DROPEFFECT_NONE;return S_OK;}
        leaveFolder();
        data=object;
        panel->closeChild();
        read();
        *effect=update(keys,at,*effect);
        POINT p{at.x,at.y};
        if(image) image->DragEnter(panel->h,object,&p,*effect);
        return S_OK;
    }
    STDMETHODIMP DragOver(DWORD keys,POINTL at,DWORD* effect) override {
        *effect=update(keys,at,*effect);
        POINT p{at.x,at.y};
        if(image) image->DragOver(&p,*effect);
        return S_OK;
    }
    STDMETHODIMP DragLeave() override {
        if(image) image->DragLeave();
        leaveFolder();data.Reset();
        if(panel) highlight(false,-1);
        return S_OK;
    }
    STDMETHODIMP Drop(IDataObject* object,DWORD keys,POINTL at,DWORD* effect) override {
        const DWORD allowed=*effect;
        data=object;
        *effect=update(keys,at,allowed);
        POINT p{at.x,at.y};
        if(image) image->Drop(object,&p,*effect);
        if(*effect!=DROPEFFECT_NONE) {
            if(!panel->folder()) panel->acceptDrop(files,text);
            else {
                // The folder object may show questions, so let go of it first.
                auto target=std::move(inner);
                destination.clear();
                *effect=allowed;
                target->Drop(object,keys,at,effect);
            }
        }
        leaveFolder();data.Reset();
        if(panel) highlight(false,-1);
        return S_OK;
    }
};

void Panel::enableDrop() {
    dropTarget=new PanelDropTarget(this);
    RegisterDragDrop(h,dropTarget);
}
void Panel::disableDrop() {
    if(!dropTarget) return;
    RevokeDragDrop(h);
    dropTarget->detach();
    dropTarget->Release();
    dropTarget=nullptr;
}
void Panel::dragItem(int index) {
    if(index<0 || index>=count()) return;
    closeChild();
    auto object=shellItemObject<IDataObject>(h,join(path,model.files[index].name));
    if(!object) return;
    dragging=true;
    DWORD effect=0;
    SHDoDragDrop(h,object.Get(),nullptr,DROPEFFECT_COPY|DROPEFFECT_MOVE|DROPEFFECT_LINK,&effect);
    dragging=false;
}
void Panel::acceptDrop(const vector<wstring>& files,const wstring& text) {
    if(photo) {
        if(files.empty()) return;
        path=files[0];fitPhoto=true;
        loadPhoto();save();
        return;
    }
    if(noteEdit) finishNote();
    wstring value=unescapeLines(escapeLines(text)); // uniform line ends
    if(!noteText.empty()) value=L"\r\n"+value;
    if(noteText.size()+value.size()>size_t(NoteLimit)) value.resize(size_t(NoteLimit)-std::min(noteText.size(),size_t(NoteLimit)));
    noteText+=value;
    measureNote();
    setScroll(limit());
    save();
}
