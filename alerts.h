#pragma once

using OfferKey = pair<string,string>;
constexpr time_t reminderPeriod=5*60;

// One clock per unresolved claim, independent of WebView reloads and retries.
struct AlertBook {
    struct Issue { string title,reason; time_t end,next; };
    map<OfferKey,Issue> issues;
    OfferKey notificationTarget;
    bool pointsTo(const OfferKey& key,time_t now)const{
        auto it=issues.find(key);
        return !key.first.empty()&&notificationTarget==key&&it!=issues.end()&&it->second.end>now;
    }
    void raise(const OfferKey& key,string title,string reason,time_t end,time_t now){
        auto& issue=issues[key];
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
        vector<string> messages;
        for(auto& [key,i]:issues){
            if(i.next>now)continue;
            // A combined alert opens the dashboard so the user can choose a profile.
            notificationTarget=messages.empty()?key:OfferKey{};
            messages.push_back((key.first.empty()?string{}:key.first+" - ")+i.title+"\n"+i.reason);
            i.next=now+reminderPeriod;
        }
        return messages;
    }
    time_t deadline(time_t wake)const{
        for(auto& [key,i]:issues)wake=min(wake,min(i.next,i.end));
        return wake;
    }
} alerts;

void notifyUser(const vector<string>& messages,bool test=false){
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
    notice.dwInfoFlags=NIIF_WARNING|NIIF_NOSOUND;
    wcscpy_s(notice.szInfoTitle,test?L"Epic Freebie Grabber":L"Epic Freebie Grabber needs attention");
    wcsncpy_s(notice.szInfo,wide(body).c_str(),_TRUNCATE);
    bool sent=trayReady && Shell_NotifyIconW(NIM_MODIFY,&notice);
    bool chime=MessageBeep(MB_ICONEXCLAMATION);
    if(!sent&&notice.hWnd)ShowWindow(notice.hWnd,SW_SHOWNOACTIVATE);
    ofstream(home/L".epic-watcher.log",ios::app)<<time(nullptr)<<(test?" test alert=":" attention issues=")<<messages.size()
        <<" notification="<<sent<<" chime="<<chime<<endl;
}
