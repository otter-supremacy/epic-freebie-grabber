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
    if(!game.empty()&&!isScan(game)){
        rememberJob(name,game,verify?"pending":"checking",time(nullptr));
        activity(name,field(game,"slug"),verify?"Checking ownership":"Checking eligibility");
    }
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
        bool yieldScan=active&&active->automatic&&fromBrowse(active->game)&&!active->closed&&
            !active->attention&&!active->auth&&!active->opened&&!active->submitted&&!active->verifyOnly&&
            !active->busy&&!needsInput(active->last,active->paymentState);
        if(active&&!active->canPark()&&!yieldScan)continue;
        auto opts=preferences(a[0]);
        auto candidates=catalog[a[1]]["games"];
        stable_sort(candidates.begin(),candidates.end(),[&](const Json& x,const Json& y){
            if(x["end"]!=y["end"])return x["end"]<y["end"];
            return failures[{a[0],field(x,"slug")}]<failures[{a[0],field(y,"slug")}];
        });
        bool preview=previewing.contains(a[0]);
        // Feed entries can disappear after checkout. Reuse saved offers only for
        // ownership checks with an outstanding reservation and a live deadline.
        for(auto& row:sql("SELECT j.game FROM jobs_v2 j JOIN pending_orders p ON p.account=j.profile AND p.slug=j.slug WHERE j.profile=? AND j.ends>? AND p.expires>? ORDER BY j.ends",
                          {a[0],to_string(now),to_string(now)})){
            auto saved=Json::parse(row[0]);
            if(!saved.is_object()||!saved.contains("path"))continue;
            if(none_of(candidates.begin(),candidates.end(),[&](const Json& x){return x["slug"]==saved["slug"];}))
                candidates.push_back(saved);
        }
        if((preview||(a[3]=="1"&&!opts.value("paused",false)))&&!catalog[a[1]].contains("error")&&!yieldScan){
            auto& pass=libraries[a[0]];
            if(pass.refresh&&pass.refresh<=now&&!active)pass=FreeGameScan{};
            if(pass.pace<=now&&(preview||!atLimit(a[0],opts,now))){
                set<string> timed;
                for(auto& g:candidates)timed.insert(field(g,"slug"));
                Json later=Json::array();
                if(!preview)for(auto& g:pass.queue){
                    auto slug=field(g,"slug");
                    if(timed.contains(slug))continue;
                    if(failures[{a[0],slug}])later.push_back(g);
                    else candidates.push_back(g);
                }
                if(!pass.complete){
                    auto page=pass.page(now);
                    page["includeSamples"]=opts.value("samples",false);
                    candidates.push_back(page);
                }
                for(auto& g:later)candidates.push_back(g);
            }
        }
        for(auto& g:candidates){
            auto slug=field(g,"slug");
            auto key=make_pair(a[0],slug);
            if(now<g.at("start").get<time_t>()||now>=g.at("end").get<time_t>())continue;
            if(auto it=retry.find(key);it!=retry.end()&&it->second>now)continue;
            if(claimed(a[0],slug)&&(!verifyCurrent||verifiedProfiles.contains(a[0])))continue;
            if(!exclusion(a[0],g,opts).empty()&&!pending(a[0],slug,now))continue;
            if(yieldScan&&fromBrowse(g))continue;
            if(active&&yieldScan){
                checkpoint(a[0]);
                active->finish("Pausing catalog scan for a timed giveaway.");
                break;
            }
            if(active){
                // Close an unsubmitted game-specific prompt before switching.
                // WM_DESTROY releases the profile and triggers a fresh scan.
                auto current=field(active->game,"slug");
                if(current==slug||alerts.issues.contains(key))continue;
                retry[{a[0],current}]=min(active->game.at("end").get<time_t>(),now+reminderPeriod);
                active->finish("Review needed for "+field(active->game,"title")+". Trying the next game.");
                break;
            }
            if(fromBrowse(g))libraries[a[0]].pace=now+betweenTitles;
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
time_t pendingDeadline=0;
void tick(){
    auto now=time(nullptr);
    bool scan=changed||now>=nextCheck||(pendingDeadline&&now>=pendingDeadline);
    for(auto& [name,pass]:libraries){
        if(pass.pace&&now>=pass.pace){pass.pace=0;scan=true;}
    }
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
            data["checked"]=now;
            for(auto& a:accounts())if(a[1]==region&&a[2]=="1"){
                auto opts=preferences(a[0]);
                for(auto& g:data["games"]){
                    auto slug=field(g,"slug");
                    if(claimed(a[0],slug)||!exclusion(a[0],g,opts).empty())continue;
                    sql("INSERT OR IGNORE INTO jobs_v2 VALUES(?,?,?,?,?,'queued',0,0,?,'')",
                        {a[0],slug,g["start"].dump(),g["end"].dump(),g.dump(),to_string(now)});
                    if(g["end"].get<time_t>()-now<=3600)
                        alerts.raise({a[0],slug},field(g,"title"),"Giveaway ends within an hour",g["end"],now);
                }
            }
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
    if(scan){
        for(auto& r:sql("SELECT o.profile,o.slug,j.game FROM orders_v2 o JOIN jobs_v2 j ON o.profile=j.profile AND o.slug=j.slug JOIN automatic_claims a ON a.account=o.profile WHERE o.created<=? AND j.ends>?",{to_string(now-900),to_string(now)})){
            auto game=Json::parse(r[2]);
            alerts.raise({r[0],r[1]},field(game,"title"),"Waiting 15 minutes or more for Epic to confirm ownership.",game.at("end"),now);
        }
        sql("UPDATE jobs_v2 SET state=CASE WHEN state='queued' THEN 'missed' ELSE 'failed' END,reason='Offer expired',updated=? WHERE ends<=? AND state IN ('checking','retry','queued') AND NOT EXISTS(SELECT 1 FROM pending_orders WHERE account=profile AND pending_orders.slug=jobs_v2.slug)",{to_string(now),to_string(now)});
        if(!filesystem::exists(appFolder()/L"upgrade.pending"))runQueue(now,start);
    }
    for(auto& [name,job]:jobs)if(job)job->poll();
    for(auto& [title,profiles]:successes){
        string line=title+" claimed by ";
        for(size_t i=0;i<profiles.size();++i)line+=(i?", ":"")+profiles[i];
        notifyUser({line},false,true);
    }
    successes.clear();
    auto previous=alerts.issues.size();
    notifyUser(alerts.due(now));
    if(previous!=alerts.issues.size())changed=true;
    if(now>=nextUpdate){
        nextUpdate=now+12*3600;
        if(filesystem::exists(appFolder()/L"Update.exe"))launchManager(false);
    }
    if(changed)render();
    auto wake=alerts.deadline(nextCheck);
    pendingDeadline=0;
    for(auto& r:sql("SELECT min(created+900) FROM orders_v2 WHERE created>?",{to_string(now-900)}))
        if(!r[0].empty()){pendingDeadline=stoll(r[0]);wake=min(wake,pendingDeadline);}
    for(auto& [name,pass]:libraries)if(pass.pace>now)wake=min(wake,pass.pace);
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
                        showDashboard(job->identityHold?mainWindow:job->hwnd);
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
    case requestUpgrade:{
        if(hwnd!=mainWindow||!requests.empty()||catalog.empty())return 0;
        for(auto& [name,job]:jobs)if(job)return 0;
        for(auto& [region,data]:catalog.items()){
            if(data.contains("error")||data.value("awaiting",false))return 0;
            auto next=data.value("next",time_t(0));
            if(next&&next<time(nullptr)+300)return 0;
        }
        KillTimer(hwnd,1);
        PostMessage(hwnd,quitWatcher,0,0);
        return 1;
    }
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
            ofstream(home/L".epic-watcher.log",ios::app)<<time(nullptr)<<" wake or clock change"<<endl;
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
            if(filesystem::exists(appFolder()/L"upgrade.pending")&&dashboardReady)
                ofstream(appFolder()/L"upgrade.ready")<<"ready";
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
            if(s.identityHold){
                try{
                    sql("DELETE FROM confirmed_signins WHERE account=?",{s.account});
                    sql("DELETE FROM automatic_claims WHERE account=?",{s.account});
                }catch(const exception&){message="Unable to persist the account pause.";}
                identityWarnings.erase(s.account);
                alerts.clearProfile(s.account);
            }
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
        bool background=mode==L"--background"||mode==L"--worker-tray"||mode==L"--candidate";
        if((mode.empty()||mode==L"--background")&&filesystem::exists(appFolder()/L"upgrade.pending")){
            launchManager(false,true);
            return 0;
        }
        const bool worker=mode==L"--worker"||mode==L"--worker-tray"||mode==L"--worker-verify";
        if(worker){
            heartbeat=workerEvent(GetCurrentProcessId(),L".pulse",false);
            normalExit=workerEvent(GetCurrentProcessId(),L".exit",true);
        }else if(mode!=L"--check"&&mode!=L"--probe"){
            if(auto existing=FindWindowW(windowClass,L"Epic Freebie Grabber")){
                if(!background)showDashboard(existing);
                return 0;
            }
            return supervise(background,verifyCurrent);
        }
        initDatabase();
        setAlertOptions();
        restoreQueue(time(nullptr));
        if(mode==L"--probe"){
            for(auto& a:accounts()){
                profileData(a[0]);
                catalog[a[1]]={{"games",Json::array()}};
            }
            runQueue(time(nullptr),[](const string&,const Json&,bool){});
            bool healthy=sql("PRAGMA quick_check").front().front()=="ok"&&!dashboardHtml().empty();
            sqlite3_close(db);
            return healthy?0:1;
        }
        error_code logError;
        auto logPath=home/L".epic-watcher.log";
        if(filesystem::file_size(logPath,logError)>2*1024*1024&&!logError){
            auto prior=home/L".epic-watcher.previous.log";
            MoveFileExW(logPath.c_str(),prior.c_str(),MOVEFILE_REPLACE_EXISTING);
        }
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
        if(wstring(arg)==L"--probe")return 1;
        MessageBoxW(nullptr,wide(e.what()).c_str(),L"Epic Freebie Grabber",MB_OK|MB_ICONERROR);
        return 1;
    }
}
