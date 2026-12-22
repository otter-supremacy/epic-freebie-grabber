#pragma once

// Only the worker owns a browser, database connection and tray icon. The launcher
// watches its own child handle. It never searches for or stops other processes.
struct MonitorHandle {
    HANDLE value;
    ~MonitorHandle(){if(value)CloseHandle(value);}
};
HANDLE heartbeat=nullptr,normalExit=nullptr;
HANDLE workerEvent(DWORD pid,const wchar_t* suffix,bool manual){
    auto name=L"Local\\EpicFreebieGrabber."+to_wstring(pid)+suffix;
    return CreateEventW(nullptr,manual,FALSE,name.c_str());
}
void markStopping(){
    if(normalExit)SetEvent(normalExit);
}
struct RestartBudget {
    unsigned failures=0;
    bool retry(ULONGLONG uptime){
        if(uptime>=15*60*1000)failures=0;
        return ++failures<=3;
    }
};
int supervise(bool background,bool verify){
    wchar_t path[MAX_PATH]{};
    if(!GetModuleFileNameW(nullptr,path,MAX_PATH))return 1;
    RestartBudget restarts;
    for(;;){
        wstring cmd=L"\""+wstring(path)+L"\" ";
        cmd+=background?L"--worker-tray":verify?L"--worker-verify":L"--worker";
        STARTUPINFOW si{sizeof(si)};
        PROCESS_INFORMATION pi{};
        if(!CreateProcessW(path,cmd.data(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&si,&pi))
            return 1;
        CloseHandle(pi.hThread);
        MonitorHandle worker{pi.hProcess};
        MonitorHandle pulse{workerEvent(pi.dwProcessId,L".pulse",false)};
        MonitorHandle stop{workerEvent(pi.dwProcessId,L".exit",true)};
        if(!pulse.value||!stop.value)return 1;
        HANDLE events[]={worker.value,stop.value,pulse.value};
        const auto born=GetTickCount64();
        int missed=0;
        bool frozen=false;
        for(;;){
            // A healthy idle worker checks in at least once every 60 seconds.
            auto state=WaitForMultipleObjects(3,events,FALSE,80000);
            if(state==WAIT_OBJECT_0+1)return 0;
            if(state==WAIT_OBJECT_0)break;
            if(state==WAIT_OBJECT_0+2){missed=0;continue;}
            if(state!=WAIT_TIMEOUT)return 1;
            if(++missed<3)continue;
            if(WaitForSingleObject(stop.value,0)==WAIT_OBJECT_0)return 0;
            if(!TerminateProcess(worker.value,ERROR_TIMEOUT))return 1;
            if(WaitForSingleObject(worker.value,10000)!=WAIT_OBJECT_0)return 1;
            frozen=true;
            break;
        }
        DWORD code=0;
        if(!GetExitCodeProcess(worker.value,&code)||code==0||
           WaitForSingleObject(stop.value,0)==WAIT_OBJECT_0)return 0;
        auto retry=restarts.retry(GetTickCount64()-born);
        ofstream(home/L".epic-watcher.log",ios::app)<<time(nullptr)
            <<(frozen?" worker unresponsive":" worker stopped")<<" code="<<code
            <<(retry?" restarting":" restart limit reached")<<endl;
        if(!retry)return 1;
        Sleep(3000*restarts.failures);
        background=true;
    }
}
