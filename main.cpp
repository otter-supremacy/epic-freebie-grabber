#define UNICODE
#define _UNICODE
#include "catalog.h"
#include <wrl.h>
#include <WebView2.h>
using namespace Microsoft::WRL;
#include "background.h"
#include "monitor.h"
#include "watcher.h"

constexpr auto windowClass=L"EpicWatcherNative";
void start(string name,Json game,bool visible){
    if(jobs[name])return;
    if(!game.empty()&&game.at("end").get<time_t>()<=time(nullptr))return;
    bool verify=!game.empty()&&(claimed(name,field(game,"slug"))||pending(name,field(game,"slug"),time(nullptr)));
    auto key=profileKey(name);
    auto path=home/L".epic-giveaway-profiles"/key;
    auto hwnd=CreateWindowW(windowClass,wide("Epic Store | "+name).c_str(),WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,CW_USEDEFAULT,1020,740,nullptr,nullptr,GetModuleHandle(nullptr),nullptr);
    if(!hwnd)throw runtime_error("Cannot create Epic window");
    auto& s=windows[hwnd]=make_shared<Session>();
    s->automatic=!visible;
    s->verifyOnly=verify;
    s->hwnd=hwnd;s->game=game;s->account=name;
    s->tag=utf8(key.substr(0,8));
    s->trace(verify?"verify only":visible?"manual start":"automatic start");
    jobs[name]=s.get();
    if(!game.empty()){
        retry.erase({name,field(game,"slug")});
        statuses[name]="Checking "+field(game,"title")+"…";
    }else statuses[name]="Waiting for Epic sign-in.";
    changed=true;
    if(visible)ShowWindow(hwnd,SW_SHOW);
    openView(*s,path);
}
// The active window is the lock. Only failed attempts have a retry deadline.
// Successful claims and uncertain orders are checked against SQLite on every launch.
template<class Launch>
void runQueue(time_t now,Launch launchJob){
    for(const auto& a:accounts()){
        auto active=jobs[a[0]];
        if(a[2]!="1"||requests.contains(a[1])||!catalog.contains(a[1]))continue;
        if(active&&!active->canPark())continue;
        for(auto& g:catalog[a[1]]["games"]){
            auto slug=field(g,"slug");
            auto key=make_pair(a[0],slug);
            if(now<g.at("start").get<time_t>()||now>=g.at("end").get<time_t>())continue;
            if(auto it=retry.find(key);it!=retry.end()&&it->second>now)continue;
            if(claimed(a[0],slug)&&(!verifyCurrent||verifiedProfiles.contains(a[0])))continue;
            if(active){
                // Close an unsubmitted game-specific prompt before switching.
                // WM_DESTROY releases the profile and triggers a fresh scan.
                auto current=field(active->game,"slug");
                if(current==slug||alerts.issues.contains(key))continue;
                retry[{a[0],current}]=min(active->game.at("end").get<time_t>(),now+reminderPeriod);
                active->finish("Review needed for "+field(active->game,"title")+". Trying the next game.");
                break;
            }
            try{launchJob(a[0],g,false);}
            catch(const exception&){
                retry[key]=nextAttempt(now,g.at("end").get<time_t>(),failures[key]++,false);
                statuses[a[0]]="Unable to start the store window.";
                if(failures[key]>=3)
                    alerts.raise(key,field(g,"title"),statuses[a[0]],g.at("end").get<time_t>(),now);
                changed=true;
            }
            break;
        }
    }
}
map<string,time_t> regionDue;
map<string,unsigned> catalogFailures;
void tick(){
    auto now=time(nullptr);
    bool scan=changed||now>=nextCheck;
    for(auto it=retry.begin();it!=retry.end();){
        if(it->second<=now){it=retry.erase(it);scan=true;changed=true;}
        else ++it;
    }
    if(now>=nextCheck){
        bool force=nextCheck==0;
        nextCheck=now+60;
        set<string> regions;
        for(auto& a:accounts())regions.insert(a[1]);
        if(regions.empty())regions.insert("IN");
        for(auto& country:regions){
            if(requests.contains(country))continue;
            if(force||now>=regionDue[country]){
                requests[country]=async(launch::async,fetch,country);
                message="Checking Epic’s catalog…";changed=true;
            }else nextCheck=min(nextCheck,regionDue[country]);
        }
    }
    for(auto it=requests.begin();it!=requests.end();){
        if(it->second.wait_for(chrono::seconds(0))!=future_status::ready){++it;continue;}
        const auto region=it->first;
        try{
            auto data=parse(it->second.get(),region,now);
            ofstream(home/L".epic-watcher.log",ios::app)<<now<<" catalog "<<region
                <<" offers="<<data["games"].size()<<" next="<<data["next"]<<" awaiting="<<data["awaiting"]<<endl;
            catalogFailures.erase(region);
            alerts.issues.erase({"",region});
            regionDue[region]=catalogDeadline(data,now);
            tm local{};
            localtime_s(&local,&now);
            char clock[24];
            strftime(clock,sizeof(clock),"%H:%M:%S",&local);
            message=string("Last checked ")+clock+(data["awaiting"]==true?
                "  ·  Waiting for Epic to publish the game. Checking every 5 seconds.":"  ·  Watching every minute");
            if(data.at("invalid")!=0)message+="  ·  Skipped malformed offers";
            data["status"]=message;
            catalog[region]=move(data);
        }catch(exception& e){
            auto count=++catalogFailures[region];
            auto delay=string(e.what()).ends_with("HTTP 429")?120:min(60,10<<min(3u,count-1));
            if(count>=3)alerts.raise({"",region},"Epic catalog ("+region+")",
                "Unable to load giveaways. Retrying automatically.",numeric_limits<time_t>::max(),now);
            regionDue[region]=now+delay;
            ofstream(home/L".epic-watcher.log",ios::app)<<now<<" catalog "<<region<<" unavailable; retry in "<<delay<<"s"<<endl;
            message=region+" catalog unavailable. Retrying in "+to_string(delay)+" seconds.";
            catalog[region]={{"error",message},{"status",message},{"games",Json::array()}};
        }
        nextCheck=min(nextCheck,regionDue[region]);
        it=requests.erase(it);
        scan=true;
        changed=true;
    }
    if(scan)runQueue(now,start);
    for(auto& [name,job]:jobs)if(job)job->poll();
    auto previous=alerts.issues.size();
    notifyUser(alerts.due(now));
    if(previous!=alerts.issues.size())changed=true;
    if(changed)render();
    auto wake=alerts.deadline(nextCheck);
    for(auto& [key,when]:retry)if(when>now)wake=min(wake,when);
    bool active=!requests.empty()||any_of(jobs.begin(),jobs.end(),[](auto& p){return p.second!=nullptr;});
    SetTimer(mainWindow,1,active?750:UINT(clamp<time_t>(wake-now,1,60)*1000),nullptr);
}

LRESULT CALLBACK dispatch(HWND hwnd,UINT event,WPARAM w,LPARAM l){
    auto found=windows.find(hwnd);
    if(found==windows.end())return DefWindowProc(hwnd,event,w,l);
    auto& s=*found->second;
    if(hwnd==mainWindow&&event==explorerStarted&&explorerStarted){addTray(hwnd);return 0;}
    switch(event){
    case trayEvent:
        if(hwnd==mainWindow){
            if(l==NIN_BALLOONUSERCLICK){
                for(const auto& [name,job]:jobs){
                    if(job&&!job->closed&&job->attention&&alerts.pointsTo({name,field(job->game,"slug")},time(nullptr))){
                        showDashboard(job->hwnd);
                        return 0;
                    }
                }
            }
            trayInput(hwnd,l);
        }
        return 0;
    case testNotification:
        if(hwnd==mainWindow)notifyUser({"Notification test. No action needed."},true);
        return 0;
    case quitWatcher:
        if(hwnd==mainWindow){markStopping();DestroyWindow(hwnd);}
        return 0;
    case WM_ENDSESSION:
        if(w)markStopping();
        return 0;
    case WM_CLOSE:
        if(hwnd==mainWindow&&trayReady&&!s.closed){
            ShowWindow(hwnd,SW_HIDE);
            ofstream(home/L".epic-watcher.log",ios::app)<<time(nullptr)<<" monitoring in tray"<<endl;
            return 0;
        }
        break;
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
        try{
            tick();
            if(heartbeat)SetEvent(heartbeat);
        }catch(exception& e){
            message=e.what();changed=true;
            ofstream(home/L".epic-watcher.log",ios::app)<<time(nullptr)<<" scheduler error; checking again"<<endl;
            SetTimer(mainWindow,1,3000,nullptr);
        }
        return 0;
    case WM_DESTROY:
        if(hwnd==mainWindow){
            if(!s.closed)markStopping();
            if(trayReady)Shell_NotifyIconW(NIM_DELETE,&tray);
            ofstream(home/L".epic-watcher.log",ios::app)<<time(nullptr)<<" stopped"<<endl;
            PostQuitMessage(s.closed?1:0);return 0;
        }
        if(!s.closed){
            s.trace("window closed before confirmation");
            if(s.automatic&&!s.game.empty()){
                auto key=make_pair(s.account,field(s.game,"slug"));
                retry[key]=nextAttempt(time(nullptr),s.game.at("end").get<time_t>(),failures[key]++,false);
                statuses[s.account]=s.submitted||s.verifyOnly?"Waiting to recheck library ownership.":"Window closed. Turn off auto-claim to pause.";
            }else statuses[s.account]=s.submitted?"Check Epic for confirmation.":"Closed before confirmation.";
        }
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
        if(wstring(arg)==L"--test-notification"){
            auto existing=FindWindowW(windowClass,L"Epic Freebie Grabber");
            return existing&&PostMessageW(existing,testNotification,0,0)?0:1;
        }
        if(wstring(arg)==L"--exit"){
            auto existing=FindWindowW(windowClass,L"Epic Freebie Grabber");
            return !existing||PostMessageW(existing,quitWatcher,0,0)?0:1;
        }
        if(wstring(arg)==L"--enable-startup")return setStartup(true)&&startsWithWindows()?0:1;
        const wstring mode=arg;
        verifyCurrent=mode==L"--verify-current"||mode==L"--worker-verify";
        bool background=mode==L"--background"||mode==L"--worker-tray";
        const bool worker=mode==L"--worker"||mode==L"--worker-tray"||mode==L"--worker-verify";
        if(worker){
            heartbeat=workerEvent(GetCurrentProcessId(),L".pulse",false);
            normalExit=workerEvent(GetCurrentProcessId(),L".exit",true);
        }else if(mode!=L"--check"){
            if(auto existing=FindWindowW(windowClass,L"Epic Freebie Grabber")){
                if(!background)showDashboard(existing);
                return 0;
            }
            return supervise(background,verifyCurrent);
        }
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
            if(existing&&!background)showDashboard(existing);
            return 0;
        }
        CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        WNDCLASSW cls{};
        cls.hInstance=instance;cls.lpszClassName=windowClass;cls.lpfnWndProc=dispatch;
        cls.hIcon=otterIcon(GetSystemMetrics(SM_CXICON));
        cls.hCursor=LoadCursor(nullptr,IDC_ARROW);
        RegisterClassW(&cls);
        mainWindow=CreateWindowW(windowClass,L"Epic Freebie Grabber",WS_OVERLAPPEDWINDOW,
            CW_USEDEFAULT,CW_USEDEFAULT,1020,680,nullptr,nullptr,instance,nullptr);
        if(!mainWindow)return 1;
        auto& main=windows[mainWindow]=make_shared<Session>();
        main->hwnd=mainWindow;
        addTray(mainWindow);
        if(!background)ShowWindow(mainWindow,SW_SHOW);
        ofstream(home/L".epic-watcher.log",ios::app)<<time(nullptr)
            <<(background?" started in background":" started")<<" tray="<<trayReady<<endl;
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
        return int(msg.wParam);
    }catch(exception& e){
        MessageBoxW(nullptr,wide(e.what()).c_str(),L"Epic Freebie Grabber",MB_OK|MB_ICONERROR);
        return 1;
    }
}
