#define UNICODE
#define _UNICODE
#include "catalog.h"
#include <wrl.h>
#include <WebView2.h>
using namespace Microsoft::WRL;
#include "watcher.h"

constexpr auto windowClass=L"EpicWatcherNative";
void start(string name,Json game,bool visible){
    if(jobs[name])return;
    if(!game.empty()&&game.at("end").get<time_t>()<=time(nullptr))return;
    bool verify=!game.empty()&&pending(name,field(game,"slug"),time(nullptr));
    auto path=home/L".epic-giveaway-profiles"/profileKey(name);
    auto hwnd=CreateWindowW(windowClass,wide("Epic Store | "+name).c_str(),WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,CW_USEDEFAULT,1020,740,nullptr,nullptr,GetModuleHandle(nullptr),nullptr);
    if(!hwnd)throw runtime_error("Cannot create Epic window");
    auto& s=windows[hwnd]=make_shared<Session>();
    s->automatic=!visible;
    s->verifyOnly=verify;
    s->hwnd=hwnd;s->game=game;s->account=name;
    jobs[name]=s.get();
    if(!game.empty()){
        retry[{name,game["slug"]}]=game.at("end").get<time_t>();
        statuses[name]="Checking "+field(game,"title")+"…";
    }else statuses[name]="Waiting for Epic sign-in.";
    changed=true;
    if(visible)ShowWindow(hwnd,SW_SHOW);
    openView(*s,path);
}
void tick(){
    auto now=time(nullptr);
    bool scan=changed||now>=nextCheck;
    for(auto& [key,when]:retry)if(when&&when<=now){when=0;scan=true;}
    if(now>=nextCheck){
        nextCheck=now+60;
        set<string> regions;
        for(auto& a:accounts())regions.insert(a[1]);
        if(regions.empty())regions.insert("IN");
        for(auto& country:regions)if(!requests.contains(country))
            requests[country]=async(launch::async,fetch,country);
        message="Checking Epic’s catalog…";changed=true;
    }
    for(auto it=requests.begin();it!=requests.end();){
        if(it->second.wait_for(chrono::seconds(0))!=future_status::ready){++it;continue;}
        const auto region=it->first;
        try{
            auto data=parse(it->second.get(),region,now);
            catalog[region]=data;
            time_t unlock=data.at("next");
            if(unlock)nextCheck=min(nextCheck,unlock>now?unlock:now+15);
            for(auto& g:data["games"])nextCheck=min(nextCheck,g["end"].get<time_t>());
            tm local{};
            localtime_s(&local,&now);
            char clock[24];
            strftime(clock,sizeof(clock),"%H:%M:%S",&local);
            message=string("Last checked ")+clock+"  ·  Watching every minute";
            if(data.at("invalid")!=0)message+="  ·  Skipped malformed offers";
        }catch(exception& e){
            message=region+" catalog unavailable. Retrying in one minute.";
            catalog[region]={{"error",e.what()},{"games",Json::array()}};
        }
        it=requests.erase(it);
        scan=true;
        changed=true;
    }
    if(scan)for(auto& a:accounts()){
        if(jobs[a[0]]||a[2]!="1"||requests.contains(a[1])||!catalog.contains(a[1]))continue;
        for(auto& g:catalog[a[1]]["games"]){
            auto slug=field(g,"slug");
            if(now>=g["end"].get<time_t>()||retry[{a[0],slug}]>now||claimed(a[0],slug))continue;
            start(a[0],g,false);
            break;
        }
    }
    for(auto& [name,job]:jobs)if(job)job->poll();
    if(changed)render();
    auto wake=nextCheck;
    for(auto& [key,when]:retry)if(when>now)wake=min(wake,when);
    bool active=!requests.empty()||any_of(jobs.begin(),jobs.end(),[](auto& p){return p.second!=nullptr;});
    SetTimer(mainWindow,1,active?750:UINT(clamp<time_t>(wake-now,1,60)*1000),nullptr);
}

LRESULT CALLBACK dispatch(HWND hwnd,UINT event,WPARAM w,LPARAM l){
    auto found=windows.find(hwnd);
    if(found==windows.end())return DefWindowProc(hwnd,event,w,l);
    auto& s=*found->second;
    switch(event){
    case WM_TIMECHANGE:
    case WM_POWERBROADCAST:
        if(hwnd==mainWindow&&(event==WM_TIMECHANGE||w==PBT_APMRESUMEAUTOMATIC||w==PBT_APMRESUMESUSPEND)){
            nextCheck=0;
            SetTimer(mainWindow,1,100,nullptr);
        }
        return TRUE;
    case WM_SIZE:resize(s);return 0;
    case WM_TIMER:
        if(w!=1)break;
        try{tick();}catch(exception& e){message=e.what();changed=true;SetTimer(mainWindow,1,3000,nullptr);}
        return 0;
    case WM_DESTROY:
        if(hwnd==mainWindow){PostQuitMessage(0);return 0;}
        if(!s.closed)statuses[s.account]=s.submitted?"Check Epic for confirmation.":"Closed before confirmation.";
        s.closed=true;
        jobs.erase(s.account);
        if(s.controller)s.controller->Close();
        s.frames.clear();s.view.Reset();s.controller.Reset();
        windows.erase(found);
        changed=true;
        return 0;
    }
    return DefWindowProc(hwnd,event,w,l);
}
#include "tests.h"
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR arg,int){
    try{
        if(wstring(arg)==L"--self-test")return selfTest();
        initDatabase();
        if(wstring(arg)==L"--check"){
            auto data=parse(fetch("IN"),"IN",time(nullptr));
            for(auto& a:accounts())data["existingProfiles"].push_back(filesystem::exists(home/L".epic-giveaway-profiles"/profileKey(a[0])/L"EBWebView"));
            ofstream("check.json")<<data;
            sqlite3_close(db);
            return 0;
        }
        auto mutex=CreateMutexW(nullptr,FALSE,L"Local\\EpicGiveawayWatcherNative");
        if(mutex&&GetLastError()==ERROR_ALREADY_EXISTS){
            auto existing=FindWindowW(windowClass,L"Epic Freebie Grabber");
            if(existing){ShowWindow(existing,SW_RESTORE);SetForegroundWindow(existing);}
            return 0;
        }
        CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        WNDCLASSW cls{};
        cls.hInstance=instance;cls.lpszClassName=windowClass;cls.lpfnWndProc=dispatch;
        cls.hCursor=LoadCursor(nullptr,IDC_ARROW);
        RegisterClassW(&cls);
        mainWindow=CreateWindowW(windowClass,L"Epic Freebie Grabber",WS_OVERLAPPEDWINDOW,
            CW_USEDEFAULT,CW_USEDEFAULT,1020,680,nullptr,nullptr,instance,nullptr);
        auto& main=windows[mainWindow]=make_shared<Session>();
        main->hwnd=mainWindow;
        ShowWindow(mainWindow,SW_SHOW);
        openView(*main,home/L".epic-giveaway-profiles"/L"dashboard");
        SetTimer(mainWindow,1,750,nullptr);
        MSG msg;
        while(GetMessage(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessage(&msg);}
        for(auto& [hwnd,s]:windows){
            s->closed=true;
            if(s->controller)s->controller->Close();
            s->frames.clear();s->view.Reset();s->controller.Reset();
        }
        windows.clear();
        sqlite3_close(db);
        CoUninitialize();
        return 0;
    }catch(exception& e){
        MessageBoxW(nullptr,wide(e.what()).c_str(),L"Epic Freebie Grabber",MB_OK|MB_ICONERROR);
        return 1;
    }
}
