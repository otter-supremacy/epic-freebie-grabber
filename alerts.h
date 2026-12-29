#pragma once

using OfferKey = pair<string,string>;
time_t reminderPeriod=5*60;
int quietStart=-1,quietEnd=-1;
bool quietAt(time_t now){
    tm local{};localtime_s(&local,&now);
    int minutes=local.tm_hour*60+local.tm_min;
    if(quietStart<0||quietEnd<0)return false;
    return quietStart<=quietEnd?minutes>=quietStart&&minutes<quietEnd:minutes>=quietStart||minutes<quietEnd;
}

// One clock per unresolved claim, independent of WebView reloads and retries.
struct AlertBook {
    struct Issue { string title,reason; time_t end,next; bool intervention=false; };
    map<OfferKey,Issue> issues;
    OfferKey notificationTarget;
    bool urgent=false;
    bool pointsTo(const OfferKey& key,time_t now)const{
        auto it=issues.find(key);
        return !key.first.empty()&&notificationTarget==key&&it!=issues.end()&&it->second.end>now;
    }
    void raise(const OfferKey& key,string title,string reason,time_t end,time_t now,bool intervention=false){
        auto& issue=issues[key];
        if(issue.intervention&&!intervention&&issue.end>now)return;
        if(intervention&&!issue.intervention)issue.next=now;
        issue.intervention=intervention;
        if(!issue.next||issue.end<=now)issue.next=now;
        issue.title=move(title);
        issue.reason=move(reason);
        issue.end=end;
    }
    void clearProfile(const string& account){
        erase_if(issues,[&](const auto& p){return p.first.first==account;});
    }
    vector<string> due(time_t now){
        erase_if(issues,[&](const auto& p){return p.second.end<=now;});
        urgent=false;
        vector<string> messages;
        for(auto& [key,i]:issues){
            if(i.next>now)continue;
            // A combined alert opens the dashboard so the user can choose a profile.
            notificationTarget=messages.empty()?key:OfferKey{};
            messages.push_back((key.first.empty()?string{}:key.first+" - ")+i.title+"\n"+i.reason);
            bool action=i.intervention;
            if(action&&i.end-now<3600)urgent=true;
            i.next=now+reminderPeriod;
            if(action&&i.end-now>=3600)i.next=min(i.next,i.end-3599);
        }
        return messages;
    }
    time_t deadline(time_t wake)const{
        for(auto& [key,i]:issues)wake=min(wake,min(i.next,i.end));
        return wake;
    }
} alerts;

void notifyUser(const vector<string>& messages,bool test=false,bool success=false){
    if(messages.empty())return;
    if(test)alerts.notificationTarget={};
    // One audible alert for simultaneous issues. Suppress the shell's extra sound.
    string body;
    for(auto& m:messages){
        if(!body.empty())body+="\n";
        body+=m;
    }
    NOTIFYICONDATAW notice{};
    notice.cbSize=sizeof(notice);
    notice.hWnd=tray.hWnd;
    notice.uID=tray.uID;
    notice.uFlags=NIF_INFO;
    notice.dwInfoFlags=(success?NIIF_INFO:NIIF_WARNING)|NIIF_NOSOUND;
    wcscpy_s(notice.szInfoTitle,test||success?L"Epic Freebie Grabber":L"Epic Freebie Grabber needs attention");
    wcsncpy_s(notice.szInfo,wide(body).c_str(),_TRUNCATE);
    bool sent=trayReady && Shell_NotifyIconW(NIM_MODIFY,&notice);
    bool chime=!success&&(test||!quietAt(time(nullptr))||alerts.urgent)&&MessageBeep(MB_ICONEXCLAMATION);
    if(!sent&&notice.hWnd)ShowWindow(notice.hWnd,SW_SHOWNOACTIVATE);
    ofstream(home/L".epic-watcher.log",ios::app)<<time(nullptr)<<(test?" test alert=":" attention issues=")<<messages.size()
        <<" notification="<<sent<<" chime="<<chime<<endl;
}
