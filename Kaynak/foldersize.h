#pragma once
// Included by main.cpp. Adds up the files inside folders on a background thread.
constexpr ULONGLONG SizeUnavailable=~0ull;

class FolderSizes {
public:
    struct Item {wstring path;ULONGLONG time=0,size=0;};
private:
    HWND window{};
    UINT message=0;
    std::thread thread;
    std::mutex lock;
    std::condition_variable wake;
    std::deque<Item> queue;
    vector<Item> ready;
    wstring current; // empty while no folder is being measured
    std::atomic<bool> cancel{false};
    bool stopping=false;

    // Every file counts, hidden ones too. Links to other folders do not.
    ULONGLONG measure(const wstring& path) const {
        // Walking a whole network share would be slow and burden the server.
        if(PathIsNetworkPathW(path.c_str())) return SizeUnavailable;
        const bool local=path.size()>2 && path[1]==L':' && path[2]==L'\\';
        vector<wstring> folders{(local?L"\\\\?\\":L"")+path}; // the prefix allows long paths
        ULONGLONG total=0;
        bool first=true;
        while(!folders.empty()) {
            const wstring folder=std::move(folders.back());
            folders.pop_back();
            WIN32_FIND_DATAW data{};
            HANDLE find=FindFirstFileExW(join(folder,L"*").c_str(),FindExInfoBasic,&data,
                                         FindExSearchNameMatch,nullptr,FIND_FIRST_EX_LARGE_FETCH);
            if(find==INVALID_HANDLE_VALUE) {
                if(first) return SizeUnavailable;
                continue;
            }
            first=false;
            do {
                if(cancel) break;
                if(!(data.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)) {
                    total+=ULONGLONG(data.nFileSizeHigh)<<32|data.nFileSizeLow;
                    continue;
                }
                if(!wcscmp(data.cFileName,L".") || !wcscmp(data.cFileName,L"..")) continue;
                if((data.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT) && IsReparseTagNameSurrogate(data.dwReserved0)) continue;
                folders.push_back(join(folder,data.cFileName));
            } while(FindNextFileW(find,&data));
            FindClose(find);
            if(cancel) break;
        }
        return total;
    }
    void run() {
        // Leave the disk and processor to other programs first.
        SetThreadPriority(GetCurrentThread(),THREAD_MODE_BACKGROUND_BEGIN);
        std::unique_lock<std::mutex> guard(lock);
        for(;;) {
            wake.wait(guard,[this]{return stopping || !queue.empty();});
            if(stopping) return;
            Item item=std::move(queue.front());
            queue.pop_front();
            current=item.path;cancel=false;
            guard.unlock();
            item.size=measure(item.path);
            guard.lock();
            current.clear();
            if(cancel) continue;
            ready.push_back(std::move(item));
            if(ready.size()==1) PostMessageW(window,message,0,0);
        }
    }
public:
    void start(HWND h,UINT msg) {window=h;message=msg;}
    // Replaces the waiting folders. The one being measured goes on if it is still wanted.
    void request(vector<Item> items) {
        std::lock_guard<std::mutex> guard(lock);
        queue.clear();
        bool keep=false;
        for(auto& item:items) {
            if(!current.empty() && item.path==current && !cancel) keep=true;
            else queue.push_back(std::move(item));
        }
        if(!current.empty() && !keep) cancel=true;
        if(queue.empty()) return;
        if(!thread.joinable()) thread=std::thread([this]{run();});
        wake.notify_one();
    }
    vector<Item> take() {
        std::lock_guard<std::mutex> guard(lock);
        return std::exchange(ready,{});
    }
    bool idle() {
        std::lock_guard<std::mutex> guard(lock);
        return queue.empty() && current.empty();
    }
    ~FolderSizes() {
        {
            std::lock_guard<std::mutex> guard(lock);
            stopping=cancel=true;
        }
        wake.notify_one();
        if(thread.joinable()) thread.join();
    }
};
