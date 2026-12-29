#pragma once
#include "dashboard.h"
#include "checkout.h"
#include "alerts.h"
#include "freegames.h"

enum class GuestStep {wait, login, reload, retry};
struct StoreLogin {
    int guests=0;
    bool redirected=false, reloaded=false;
    GuestStep guest(){
        if(++guests<(redirected?12:6))return GuestStep::wait;
        guests=0;
        if(!redirected){redirected=true;return GuestStep::login;}
        if(!reloaded){reloaded=true;return GuestStep::reload;}
        return GuestStep::retry;
    }
};
enum class Recovery {wait, reload, retry, verify, attention};
// Prompts that belong to the account owner must survive network timeouts.
bool needsInput(const wstring& page,const wstring& payment){
    return page==L"\"security\""||page==L"\"denied\""||page==L"\"confirm\""||
        page==L"\"login\""||page.starts_with(L"\"age")||
        payment==L"\"check-terms\""||payment==L"\"confirm\""||payment==L"\"security\"";
}
bool changed=true;
bool dashboardReady=false;
struct Session : enable_shared_from_this<Session> {
    string account;
    Json game;
    HWND hwnd{};
    ComPtr<ICoreWebView2Controller> controller;
    ComPtr<ICoreWebView2> view;
    vector<ComPtr<ICoreWebView2Frame2>> frames;
    bool identityHold=false,confirmSession=false,inspecting=false,sessionConfirmed=false;
    string identity,rememberedId;
    bool busy=false, opened=false, submitted=false, auth=false, closed=false;
    bool checking=true, remembered=false;
    StoreLogin login;
    bool automatic=false, verifyOnly=false, consent=false;
    bool storeLoginTried=false, refreshed=false;
    int httpStatus=0, webError=0;
    string loadReason()const{
        if(httpStatus>=400)return "Epic returned HTTP "+to_string(httpStatus);
        if(webError)return "Epic connection failed (WebView2 error "+to_string(webError)+")";
        if(!view)return "The browser profile could not open";
        if(last==L"\"guest\"")return "Epic did not restore the saved sign-in";
        if(opened||attempts)return "Checkout did not open";
        if(last==L"\"product\"")return "Epic did not show an available Get button";
        return checking?"Epic sign-in page timed out":"Game page timed out";
    }
    bool canStartStoreLogin()const{
        return !checking&&login.redirected&&login.reloaded&&login.guests>=5&&
            !storeLoginTried&&!opened&&!auth&&!submitted&&!verifyOnly&&paymentState.empty();
    }
    time_t sentAt=0,scriptStarted=0;
    bool attention=false;
    bool canPark()const{
        // A security/identity prompt, an unknown gate or a possible order stays
        // on the original profile. Only unsubmitted game-specific prompts yield.
        if(!attention||!automatic||closed||game.empty()||submitted||verifyOnly||
           auth||checking||httpStatus>=400||webError)return false;
        if(last.starts_with(L"\"age"))return !opened&&paymentState.empty();
        if(needsInput(last,paymentState))return false;
        return opened&&(paymentState==L"\"check-price\""||paymentState==L"\"check-title\""||
                       paymentState==L"\"check-total\"");
    }
    void raiseAlert(const string& reason){
        if(automatic&&!game.empty())
            alerts.raise({account,field(game,"slug")},field(game,"title"),reason,
                         game.at("end").get<time_t>(),time(nullptr),attention&&!fromBrowse(game));
    }
    void resolved(){
        if(alerts.issues.erase({account,field(game,"slug")})||attention)changed=true;
        attention=false;
    }
    Recovery recovery(time_t now)const{
        if(!automatic&&game.empty())return Recovery::wait;
        if(needsInput(last,paymentState))return Recovery::wait;
        if(submitted&&!verifyOnly)
            return now-sentAt>=90?Recovery::verify:Recovery::wait;
        if(!automatic)return Recovery::wait;
        if(busy)return now-scriptStarted>=35?Recovery::retry:Recovery::wait;
        auto elapsed=now-started;
        if(elapsed<0)return Recovery::retry;
        if(httpStatus==429)return Recovery::retry;
        if(httpStatus==403||httpStatus==401)return elapsed>=12?Recovery::attention:Recovery::wait;
        if(webError||httpStatus>=500)return elapsed>=10?Recovery::retry:Recovery::wait;
        if(verifyOnly)return elapsed>=45?Recovery::retry:Recovery::wait;
        if(opened){
            if(paymentState==L"\"ready\"")return elapsed>=65?Recovery::attention:Recovery::wait;
            if(elapsed<65)return Recovery::wait;
            if(!paymentState.empty()&&paymentState!=L"\"review\"")return Recovery::attention;
            return Recovery::retry;
        }
        if(elapsed>=60)return Recovery::retry;
        if(view&&!auth&&!refreshed&&last==L"\"wait\""&&elapsed>=20)return Recovery::reload;
        return Recovery::wait;
    }
    int attempts=0, returns=0;
    unsigned navigation=0;
    wstring last, paymentState,previousPage;
    string tag;
    void trace(const string& event)const{
        ofstream(home/L".epic-watcher.log",ios::app)<<time(nullptr)<<" "<<tag<<" "
            <<field(game,"slug")<<" "<<event<<endl;
    }
    string birth="null";
    time_t started=time(nullptr);
    void show(string reason);
    void progress(string reason);
    void recover(string reason={});
    void verify();
    bool canGet()const{
        return last==L"\"product\""&&!isScan(game)&&!verifyOnly&&!auth&&!opened&&!submitted&&attempts<2;
    }
    void resetAfterLogin(){
        auth=opened=false;
        attempts=0;
        paymentState.clear();
        started=time(nullptr);
    }
    void navigate(string url){
        ++navigation;
        started=time(nullptr);
        httpStatus=webError=0;
        frames.clear();
        paymentState.clear();
        last.clear();
        if(FAILED(view->Navigate(wide(url).c_str())))recover();
    }
    void finish(string reason);
    void skipCatalogTitle();
    void poll();
    void inspectPayment();
    void owned();
};
HWND mainWindow;
map<HWND,shared_ptr<Session>> windows;
map<string,Session*> jobs;
map<string,string> statuses;
map<string,future<Json>> requests;
map<pair<string,string>,time_t> retry;
map<pair<string,string>,unsigned> failures;
bool verifyCurrent=false;
set<string> verifiedProfiles;
int retrySeconds(unsigned failuresSoFar){
    return min(300,15 << min(failuresSoFar,5u));
}
time_t nextAttempt(time_t now,time_t end,unsigned count,bool throttled){
    int delay=retrySeconds(count);
    if(throttled)delay=max(delay,120);
    else if(end-now<delay*2)delay=max(15,int((end-now)/2));
    return min(end,now+delay);
}
Json catalog=Json::object();
string message="Checking Epic’s catalog…";
time_t nextCheck=0;
vector<Row> accounts(){
    return sql("SELECT name,country,EXISTS(SELECT 1 FROM automatic_claims WHERE account=name),EXISTS(SELECT 1 FROM free_library WHERE account=name) FROM accounts ORDER BY name");
}
bool claimed(string name,string slug){
    return !sql("SELECT 1 FROM claims WHERE account=? AND slug=?",{name,slug}).empty();
}
#include "storage.h"
#include "distribution.h"
set<string> previewing;
map<string,string> identityWarnings;
map<string,vector<string>> successes;
void setAlertOptions(){
    auto settings=preferences("");
    reminderPeriod=60*clamp(settings.value("minutes",5),1,1440);
    quietStart=settings.value("quietStart",-1);
    quietEnd=settings.value("quietEnd",-1);
}
void render(){
    auto& main=*windows.at(mainWindow);
    if(!main.view)return;
    Json profiles=Json::array();
    for(auto& a:accounts()){
        auto profile=profileData(a[0]);
        auto job=jobs[a[0]];
        auto status=statuses[a[0]];
        if(status.empty()&&a[2]=="1"&&catalog.contains(a[1])&&!catalog[a[1]].contains("error"))
            status="Watching for the next giveaway.";
        time_t due=0;
        if(!job&&a[2]=="1")for(auto& [key,when]:retry)
            if(key.first==a[0]&&when>time(nullptr)&&(!due||when<due))due=when;
        Json issues=Json::object();
        for(auto& [key,i]:alerts.issues)
            if(key.first==a[0])issues[key.second]=i.reason;
        profile.update(Json{{"issues",issues},{"name",a[0]},{"country",a[1]},{"auto",a[2]=="1"},{"previewing",previewing.contains(a[0])},{"identityWarning",identityWarnings[a[0]]},
            {"allFree",a[3]=="1"},{"freeStatus",a[3]=="1"?libraries[a[0]].summary():""},
            {"retryAt",due},{"attention",job&&job->attention},
            {"status",status},{"busy",job!=nullptr},{"job",job?field(job->game,"slug"):""}});
        profile["consent"]=!sql("SELECT 1 FROM free_checkout_consent WHERE account=?",{a[0]}).empty();
        profile["filters"]=Json::object();
        if(catalog.contains(a[1]))for(auto& g:catalog[a[1]]["games"])
            profile["filters"][field(g,"slug")]=exclusion(a[0],g,profile["options"]);
        profiles.push_back(move(profile));
    }
    Json data={{"alerts",preferences("")},{"accounts",profiles},{"catalog",catalog},{"message",message},
        {"startup",startsWithWindows()},{"tray",trayReady}};
    data["notice"]=notice;notice.clear();
    data["update"]=updateStatus();
    data["rollback"]=filesystem::exists(appFolder()/L"previous.exe");
    main.view->PostWebMessageAsJson(wide(data.dump()).c_str());
    changed=false;
}
void Session::progress(string reason){
    if(statuses[account]!=reason){statuses[account]=reason;changed=true;}
}
void Session::show(string reason){
    if(closed)return;
    if(!attention){
        attention=true;changed=true;
        if(IsIconic(hwnd))ShowWindow(hwnd,SW_RESTORE);
    }
    raiseAlert(reason);
    if(statuses[account]!=reason){statuses[account]=reason;changed=true;}
    if(!IsWindowVisible(hwnd))ShowWindow(hwnd,SW_SHOW);
}
void Session::finish(string reason){
    if(closed)return;
    statuses[account]=reason;
    closed=true;
    if(hwnd)PostMessage(hwnd,WM_CLOSE,0,0);
    changed=true;
}
void Session::skipCatalogTitle(){
    auto slug=field(game,"slug");
    auto& pass=libraries[account];
    pass.remove(slug);
    ++pass.skipped;
    checkpoint(account);
    rememberJob(account,game,"skipped",time(nullptr),0,0,"No eligible free checkout");
    retry.erase({account,slug});
    failures.erase({account,slug});
    resolved();
    trace("no eligible free checkout; skipped for this scan");
    finish("Skipped "+field(game,"title")+". No confirmed free offer.");
}
void Session::recover(string reason){
    if(closed)return;
    if(!automatic||game.empty()){
        show(reason.empty()?loadReason()+". Check the Epic window.":reason);
        return;
    }
    auto key=make_pair(account,field(game,"slug"));
    auto now=time(nullptr);
    if(fromBrowse(game)&&!isScan(game)&&!submitted&&!verifyOnly&&
       !webError&&httpStatus==200&&!checking&&!auth&&!needsInput(last,paymentState)&&
       (last==L"\"product\""||last==L"\"signed\""||last==L"\"wait\"")&&!opened&&failures[key]>=1){
        skipCatalogTitle();return;
    }
    auto due=nextAttempt(now,game.at("end").get<time_t>(),failures[key]++,httpStatus==429);
    if(fromBrowse(game)&&libraries.contains(account)){
        auto& pass=libraries.at(account);
        if(httpStatus==429)pass.pace=max(pass.pace,due);
        // Give other titles a chance before the next retry of this one.
        auto item=find_if(pass.queue.begin(),pass.queue.end(),[&](const Json& g){
            return field(g,"slug")==key.second;
        });
        if(item!=pass.queue.end())rotate(item,item+1,pass.queue.end());
    }
    retry[key]=due;
    if(submitted||verifyOnly)reason="Waiting for Epic to confirm library ownership";
    else if(reason.empty())reason=loadReason();
    auto order=sql("SELECT created FROM orders_v2 WHERE profile=? AND slug=?",{account,key.second});
    rememberJob(account,game,order.empty()?"retry":"pending",now,due,failures[key],reason);
    checkpoint(account);
    activity(account,key.second,reason);
    if((order.empty()&&failures[key]>=3)||(!order.empty()&&now>=stoll(order[0][0])+900))raiseAlert(reason);
    trace(reason+"; retry in "+to_string(due-now)+"s");
    finish(reason+".");
}
void Session::verify(){
    if(closed||verifyOnly||!submitted)return;
    verifyOnly=true;
    opened=false;
    busy=false;
    auth=false;
    submitted=false; // The database reservation and verifyOnly still prohibit checkout.
    returns=0;
    login={};
    progress("Checking library ownership with Epic…");
    navigate(storeUrl(game));
}
void Session::owned(){
    try {
        record(account,game);
        if(libraries.contains(account)){libraries[account].remove(field(game,"slug"));checkpoint(account);}
        bool acquired=!sql("SELECT 1 FROM ownership_v2 WHERE profile=? AND slug=? AND source='claimed'",{account,field(game,"slug")}).empty();
        activity(account,field(game,"slug"),acquired?"Claim confirmed":"Ownership verified");
        if(acquired&&!verifyCurrent)successes[field(game,"title")].push_back(account);
        resolved();
        if(verifyCurrent)verifiedProfiles.insert(account);
        const auto key=make_pair(account,field(game,"slug"));
        retry.erase(key);failures.erase(key);
        trace(sentAt?"submitted and verified":"ownership verified");
        finish(field(game,"title")+(sentAt?" claimed and verified.":" is in your library."));
    } catch(exception& e){show(e.what());}
}
void Session::inspectPayment(){
    if(frames.empty()||inspecting||identityHold)return;
    inspecting=true;
    auto remaining=make_shared<size_t>(frames.size());
    auto results=make_shared<vector<pair<ComPtr<ICoreWebView2Frame2>,wstring>>>();
    auto source=wide("("+string(paymentScript)+")("+game.dump()+",false,"+(consent?"true":"false")+")");
    for(auto frame:frames){
        auto callback=Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
            [this,candidate=frame,keep=shared_from_this(),remaining,results,version=navigation,count=frames.size()](HRESULT hr,LPCWSTR value)->HRESULT{
                if(SUCCEEDED(hr)&&value&&wstring_view(value)!=L"\"wait\""&&wstring_view(value)!=L"null")
                    results->emplace_back(candidate,value);
                if(--*remaining)return S_OK;
                inspecting=false;
                if(closed||identityHold||version!=navigation||count!=frames.size()||!opened||auth||verifyOnly)return S_OK;
                if(results->empty())return S_OK;
                if(results->size()!=1){paymentState=L"\"ambiguous\"";show("Review multiple checkout frames in Epic.");return S_OK;}
                auto& [frame,state]=results->front();
                if(
                   last==L"\"security\""||last==L"\"denied\""||
                   find(frames.begin(),frames.end(),frame)==frames.end())return S_OK;
                if(state!=L"\"wait\""&&state!=L"null"&&state!=paymentState&&state.size()<32){
                    paymentState=state;
                    trace("checkout "+utf8(state));
                }
                if(state==L"\"confirm\"")show("Confirm your account in Epic to continue checkout.");
                if(state==L"\"security\"")show("Complete Epic’s security check to continue checkout.");
                if(state==L"\"check-terms\"")show("Review the terms in Epic. Automatic confirmation is paused.");
                if(state==L"\"receipt\""){resolved();verify();return S_OK;}
                if(state==L"\"ready\"")resolved();
                if(state==L"\"ready\""&&!submitted&&!verifyOnly&&opened&&!auth&&time(nullptr)<game.at("end").get<time_t>()){
                    try{
                        if(automatic&&(sql("SELECT 1 FROM automatic_claims WHERE account=?",{account}).empty()||
                           (fromBrowse(game)&&!includeFree(account)))){
                            finish("Auto-claim paused.");return S_OK;
                        }
                        auto rules=preferences(account);
                        if(!exclusion(account,game,rules).empty()||(fromBrowse(game)&&(rules.value("paused",false)||atLimit(account,rules,time(nullptr))))){
                            finish("Claim paused by profile rules.");return S_OK;
                        }
                        if(!reserveOrder(account,game,time(nullptr))){
                            verifyOnly=true;opened=false;
                            progress("Checking library ownership with Epic…");
                            navigate(storeUrl(game));
                            return S_OK;
                        }
                    }catch(const exception& e){show(e.what());return S_OK;}
                    submitted=true;
                    sentAt=started=time(nullptr);
                    progress("Waiting for Epic to confirm the order…");
                    auto script=wide("("+string(paymentScript)+")("+game.dump()+",true,"+(consent?"true":"false")+")");
                    auto dispatchResult=frame->ExecuteScript(script.c_str(),Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
                        [this,keep=shared_from_this()](HRESULT result,LPCWSTR response)->HRESULT{
                            if(closed)return S_OK;
                            if(SUCCEEDED(result)&&response&&wstring(response)==L"\"sent\""){
                                try{
                                    sql("UPDATE orders_v2 SET sent=1 WHERE profile=? AND slug=?",{account,field(game,"slug")});
                                    rememberJob(account,game,"pending",time(nullptr));
                                    activity(account,field(game,"slug"),"Order submitted");
                                }catch(...){trace("confirmation audit unavailable");}
                                trace("checkout sent");
                            }else{
                                trace("checkout unconfirmed");
                                progress("Waiting for library confirmation. No second order will be sent.");
                            }
                            return S_OK;
                        }).Get());
                    if(FAILED(dispatchResult)){
                        try{
                            releaseUnsent(account,game);
                            submitted=false;sentAt=0;
                            recover("Checkout closed before the order was sent");
                        }catch(const exception& e){show(e.what());}
                    }
                }
                return S_OK;
            });
        auto result=frame->ExecuteScript(source.c_str(),callback.Get());
        if(FAILED(result))callback->Invoke(result,nullptr);
    }
}
void Session::poll(){
    if(closed||identityHold)return;
    const auto now=time(nullptr);
    if(!game.empty()&&now>=game.at("end").get<time_t>()){
        finish(submitted||verifyOnly?"Giveaway ended. Check Epic’s library for the order.":"Giveaway ended.");
        return;
    }
    switch(recovery(now)){
    case Recovery::verify:
        trace("confirmation timed out; checking ownership only");
        verify();return;
    case Recovery::retry:
        recover();return;
    case Recovery::attention:
        show(httpStatus==401||httpStatus==403?"Review the Epic sign-in window.":"Check the title, price and terms shown by Epic.");
        break;
    case Recovery::reload:
        refreshed=true;
        trace(checking?"reloading sign-in page":"reloading game page");
        progress("Epic is slow to respond. Reloading the page…");
        started=time(nullptr);
        frames.clear();
        if(FAILED(view->Reload()))recover();
        return;
    case Recovery::wait:break;
    }
    if(busy||!view)return;
    auto input=game;
    input["checkIdentity"]=true;
    input["identity"]=identity.empty()?rememberedId:identity;
    input["confirmSession"]=confirmSession;
    input["sessionMatched"]=sessionConfirmed||(!identity.empty()&&rememberedId==identity);
    bool trustedAge=false;
    if(last.starts_with(L"\"age")&&!submitted&&!game.empty()&&!verifyOnly){
        LPWSTR uri=nullptr;
        if(SUCCEEDED(view->get_Source(&uri))&&uri)
            trustedAge=wstring_view(uri).starts_with(L"https://store.epicgames.com/");
        CoTaskMemFree(uri);
    }
    auto source=wide("("+string(productScript)+")("+input.dump()+","+(canGet()?"true":"false")+","+
        (trustedAge?birth:"null")+","+(!remembered&&!submitted&&!game.empty()?"true":"false")+","+
        (canStartStoreLogin()?"true":"false")+")");
    busy=true;scriptStarted=now;
    auto hr=view->ExecuteScript(source.c_str(),Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
        [this,keep=shared_from_this(),version=navigation](HRESULT result,LPCWSTR value)->HRESULT{
            if(navigation!=version)return S_OK;
            busy=false;
            if(closed||FAILED(result)||!value)return S_OK;
            wstring state=value;
            try {
                if(state.starts_with(L"{\"remembered\":")){
                    rememberedId=field(Json::parse(utf8(state)),"remembered");
                    confirmSession=identity.empty()||rememberedId!=identity;
                    state=L"\"remembered\"";
                }
                if(state==L"\"identity-needed\""||state.starts_with(L"{\"identity\":")){
                    auto id=state.starts_with(L"{")?field(Json::parse(utf8(state)),"identity"):"";
                    if(!id.empty()&&identity.empty()&&!confirmSession){
                        identity=id;
                        sessionConfirmed=true;
                        auto opts=preferences(account);opts["identity"]=id;saveOptions(account,opts);
                        return S_OK;
                    }
                    if(!id.empty()&&identity.empty())rememberedId=id;
                    identityHold=true;
                    identityWarnings[account]=id.empty()||identity.empty()?"Confirm the signed-in account":"Different Epic account detected";
                    trace("profile confirmation required");
                    activity(account,field(game,"slug"),identityWarnings[account]);
                    show(identityWarnings[account]+". Check the account in Epic, then choose a profile on the dashboard.");
                    showDashboard(mainWindow);
                    return S_OK;
                }
                if(isScan(game)&&state.starts_with(L"{")){
                    // Wait for two identical reads so a loading grid is not a complete page.
                    if(previousPage!=state){previousPage=state;return S_OK;}
                    if(!includeFree(account)&&!previewing.contains(account)){finish("Free game scan stopped.");return S_OK;}
                    auto& pass=libraries[account];
                    pass.append(account,Json::parse(utf8(state)),time(nullptr));
                    if(previewing.contains(account))previewing.erase(account);
                    else checkpoint(account);
                    resolved();
                    retry.erase({account,scanSlug});failures.erase({account,scanSlug});
                    trace("catalog page read; eligible="+to_string(pass.seen.size()));
                    finish(pass.summary());
                    return S_OK;
                }
                previousPage.clear();
                if(state!=last){
                    last=state;
                    // Loading a blank page is not confirmation that a challenge cleared.
                    if(attention&&paymentState.empty()&&(state==L"\"signed\""||state==L"\"owned\""||
                       state==L"\"opened\""||state==L"\"product\""))resolved();
                    if(state.size()<32)trace(utf8(state));
                }
                if(state!=L"\"guest\"")login.guests=0;
                if(state==L"\"security\""||state==L"\"denied\""){
                    show(state==L"\"security\""?"Epic requires a security check. Complete it in the store window.":"Epic denied access. Check the store window.");
                    started=time(nullptr);
                    return S_OK;
                }
                if(state==L"\"signed\""){
                    if(submitted||(!checking&&!auth&&time(nullptr)-started<6))return S_OK;
                    sql("INSERT OR IGNORE INTO confirmed_signins VALUES(?)",{account});
                    if(game.empty()){
                        for(auto& [key,when]:retry)if(key.first==account)when=0;
                        finish("Epic sign-in confirmed.");
                    }else if(returns<3){
                        ++returns;
                        refreshed=false;
                        checking=false;
                        resetAfterLogin();
                        progress("Signed in. Checking "+field(game,"title")+"…");
                        navigate(storeUrl(game));
                    }else if(automatic)recover("Epic redirected away from the game");
                    else show("Epic redirected away from the game. Check the store window.");
                } else if(state==L"\"guest\""&&!submitted){
                    if(opened&&time(nullptr)-started<20){
                        if(!auth&&!verifyOnly)inspectPayment();
                        return S_OK;
                    }
                    if(!paymentState.empty()){
                        if(opened&&!auth&&!verifyOnly)inspectPayment();
                        return S_OK;
                    }
                    auto step=login.guest();
                    if(step==GuestStep::login){
                        auth=true;opened=false;
                        progress("Restoring your Epic session…");
                        navigate("https://www.epicgames.com/id/login?redirectUrl=https%3A%2F%2Fstore.epicgames.com%2Ffree-games%3Flang%3Den-US");
                    }else if(step==GuestStep::reload&&!game.empty()){
                        trace("refreshing stale product session");
                        resetAfterLogin();
                        progress("Refreshing Epic’s sign-in on the game page…");
                        navigate(storeUrl(game));
                    }else if(step!=GuestStep::wait){
                        if(automatic){
                            resetAfterLogin();
                            recover();
                        }else show("Epic still shows this profile as signed out. Sign in in the store window.");
                    }
                } else if(state==L"\"store-login\""){
                    storeLoginTried=opened=true;
                    started=time(nullptr);
                    progress("Continuing sign-in through the game page…");
                } else if(state==L"\"remembered\""){
                    login.redirected=true;
                    remembered=auth=true;
                    started=time(nullptr);
                    progress("Signing in with this profile’s saved Epic account…");
                } else if(state==L"\"login\""){
                    sessionConfirmed=false;
                    confirmSession=rememberedId.empty()||rememberedId!=identity;
                    if(!auth)started=time(nullptr);
                    auth=true;
                    if(!automatic||time(nullptr)-started>12)show("Complete sign-in or account confirmation in Epic.");
                } else if(state.starts_with(L"\"age")&&birth!="null"&&state!=L"\"age-manual\""&&time(nullptr)-started<35){
                    progress("Completing Epic’s age check…");
                } else if(state.starts_with(L"\"age")){
                    show("Epic requires your date of birth. Complete the age check in this account’s store window. Claiming will resume automatically.");
                } else if(state==L"\"confirm\""){
                    show("Confirm your account in Epic to continue checkout.");
                } else if(state==L"\"unavailable\""&&fromBrowse(game)&&!verifyOnly&&!submitted){
                    if(time(nullptr)-started>=15)skipCatalogTitle();
                } else if(state==L"\"owned\"")owned();
                else if(state==L"\"receipt\"")verify();
                else if(state==L"\"product\""&&submitted&&!verifyOnly&&time(nullptr)-sentAt>12)verify();
                else if(state==L"\"product\""&&verifyOnly&&time(nullptr)-started>12){
                    // Epic can render the product before loading the account's entitlements.
                    // Automatic sessions use the full verification deadline in recovery().
                    if(!automatic)show("An earlier order is unconfirmed. Check Epic’s library. No second order will be sent.");
                }
                else if(state==L"\"product\""&&auth&&!submitted){
                    resetAfterLogin();
                } else if(state==L"\"product\""&&opened&&!submitted&&paymentState.empty()&&time(nullptr)-started>20){
                    if(attempts<2)opened=false;
                    else if(paymentState.empty()&&automatic){opened=false;recover();}
                    else show("Epic did not confirm the order. Check the store window.");
                } else if(state==L"\"opened\""||state==L"\"checkout\""){
                    if(state==L"\"opened\""){++attempts;started=time(nullptr);progress("Opening checkout…");}
                    if(state==L"\"checkout\""&&!opened)started=time(nullptr);
                    auth=false;opened=true;
                }
                // A dynamically inserted checkout may appear after Get and lack a matching iframe selector.
                if(!closed&&opened&&!auth&&!verifyOnly)inspectPayment();
            } catch(exception& e){show(e.what());}
            return S_OK;
        }).Get());
    if(FAILED(hr))busy=false;
}
void start(string name,Json game,bool visible);
void command(const Json& cmd){
    auto action=field(cmd,"action"),name=field(cmd,"account");
    changed=true;
    if(action=="ready"){dashboardReady=true;return;}
    if(action=="export"){exportCsv(mainWindow);return;}
    if(action=="update"||action=="rollback"){launchManager(action=="rollback");return;}
    if(action=="notes"){
        ShellExecuteW(nullptr,L"open",L"https://github.com/otter-supremacy/epic-freebie-grabber/releases",nullptr,nullptr,SW_SHOWNORMAL);
        return;
    }
    if(action=="alerts"){
        saveOptions("",{{"minutes",clamp(cmd.value("minutes",5),1,1440)},
            {"quietStart",clamp(cmd.value("quietStart",-1),-1,1439)},{"quietEnd",clamp(cmd.value("quietEnd",-1),-1,1439)}});
        setAlertOptions();
        for(auto& [key,i]:alerts.issues)i.next=time(nullptr)+reminderPeriod;
        return;
    }
    if(action=="exit"){PostMessage(mainWindow,quitWatcher,0,0);return;}
    if(action=="startup"){
        if(!setStartup(cmd.at("enabled").get<bool>()))message="Windows could not update startup settings.";
        return;
    }
    if(action=="refresh"){
        ofstream(home/L".epic-watcher.log",ios::app)<<time(nullptr)<<" manual catalog refresh"<<endl;
        nextCheck=0;return;
    }
    if(action=="show"){
        auto job=jobs.find(name);
        if(job!=jobs.end()&&job->second&&!job->second->closed)showDashboard(job->second->hwnd);
        return;
    }
    if(action=="add"){
        string country=field(cmd,"country");
        if(name.empty()||name.size()>192||!regex_match(country,regex("[A-Z]{2}")))return;
        if(!sql("SELECT 1 FROM accounts WHERE name=?",{name}).empty()){message="Account label already exists.";return;}
        sql("BEGIN IMMEDIATE");
        try{
            sql("INSERT INTO accounts VALUES(?,?)",{name,country});
            sql("INSERT INTO automatic_claims VALUES(?)",{name});
            sql("COMMIT");
        }catch(...){sql("ROLLBACK");throw;}
        nextCheck=0;
        start(name,Json::object(),true);
        return;
    }
    for(auto& a:accounts())if(a[0]==name){
        if(action=="pauseScan"){
            auto opts=preferences(name);
            opts["paused"]=cmd.value("enabled",false);
            saveOptions(name,opts);
            checkpoint(name);
            auto job=jobs[name];
            if(opts["paused"]==true&&job&&fromBrowse(job->game)&&!job->sentAt&&!job->submitted&&!job->attention&&!job->verifyOnly&&!job->opened)
                job->finish("Catalog paused.");
        }else if(action=="confirmProfile"||action=="separate"){
            auto j=jobs[name];
            if(!j||!j->identityHold)return;
            if(action=="confirmProfile"&&identityWarnings[name]=="Confirm the signed-in account"){
                j->confirmSession=false;
                j->sessionConfirmed=true;
                if(!j->rememberedId.empty()){
                    auto opts=preferences(name);
                    opts["identity"]=j->rememberedId;
                    saveOptions(name,opts);
                    j->identity=j->rememberedId;
                }
                j->identityHold=false;
                j->resolved();
                j->started=time(nullptr);
                j->progress("Checking the confirmed account…");
            }else{
                sql("DELETE FROM automatic_claims WHERE account=?",{name});
                sql("DELETE FROM confirmed_signins WHERE account=?",{name});
                j->resolved();
                j->finish("Sign in to the original account to resume.");
            }
            identityWarnings.erase(name);
        }else if(action=="rules"){
            auto opts=preferences(name);
            for(auto key:{"include","excludeGenres","exclude"}){
                auto value=field(cmd,key);
                if(value.size()>4096){notice="Shorten the list before saving.";return;}
                opts[key]=value;
            }
            opts["limit"]=clamp(cmd.value("limit",0),0,10000);
            opts["dlc"]=cmd.value("dlc",false);
            opts["samples"]=cmd.value("samples",false);
            saveOptions(name,opts);
            if(cmd.value("consent",false))sql("INSERT OR IGNORE INTO free_checkout_consent VALUES(?)",{name});
            else sql("DELETE FROM free_checkout_consent WHERE account=?",{name});
            if(auto j=jobs[name];j&&!j->submitted&&!j->verifyOnly&&!j->game.empty()&&!j->attention)
                j->finish("Applying updated rules.");
            notice=statuses[name]="Preferences saved.";
            nextCheck=0;
        }else if(action=="preview"&&!jobs[name]&&a[2]=="1"&&a[3]!="1"){
            if(libraries[name].complete)libraries[name]=FreeGameScan{};
            previewing.insert(name);
            nextCheck=0;
        }else if(action=="allFree"){
            previewing.erase(name);
            if(cmd.value("enabled",false)){
                if(a[2]!="1")return;
                sql("INSERT OR IGNORE INTO free_library VALUES(?)",{name});
                checkpoint(name);
                nextCheck=0;
            }else{
                sql("DELETE FROM free_library WHERE account=?",{name});
                auto job=jobs[name];
                if(job&&fromBrowse(job->game)&&!job->submitted&&!job->sentAt)
                    job->finish("Free game scan stopped. Watching limited-time giveaways.");
                auto clear=[&](string slug){
                    OfferKey key{name,slug};
                    retry.erase(key);failures.erase(key);alerts.issues.erase(key);
                };
                clear(scanSlug);
                for(auto& g:libraries[name].queue)clear(field(g,"slug"));
                libraries.erase(name);
                sql("DELETE FROM scans_v2 WHERE profile=?",{name});
                if(!job)statuses.erase(name);
            }
        }else if(action=="toggle"){
            sql(cmd.value("enabled",false)?"INSERT OR IGNORE INTO automatic_claims VALUES(?)":"DELETE FROM automatic_claims WHERE account=?",{name});
            if(!cmd.value("enabled",false))alerts.clearProfile(name);
            if(auto job=jobs[name];!cmd.value("enabled",false)&&job&&job->automatic&&!job->submitted)
                job->finish("Auto-claim paused.");
            if(cmd.value("enabled",false)){
                for(auto& [key,when]:retry)if(key.first==name)when=0;
                nextCheck=0;
            }
        } else if(!jobs[name]){
            if(action=="login")start(name,Json::object(),true);
            if(action=="claim"&&!requests.contains(a[1])&&identityWarnings[name].empty())for(auto& g:catalog[a[1]]["games"])
                if(field(g,"slug")==field(cmd,"slug")&&!claimed(name,g["slug"])&&exclusion(name,g,preferences(name)).empty())start(name,g,true);
        }
    }
}

void resize(Session& session){
    RECT rect;
    GetClientRect(session.hwnd,&rect);
    if(session.controller)session.controller->put_Bounds(rect);
}
void setup(Session& s){
    auto view=s.view;
    EventRegistrationToken token{};
    if(s.hwnd==mainWindow){
        view->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
            [](auto*,ICoreWebView2NavigationStartingEventArgs* args)->HRESULT{
                LPWSTR uri=nullptr;
                args->get_Uri(&uri);
                wstring_view target=uri?uri:L"";
                if(!target.starts_with(L"data:text/html")&&target!=L"about:blank"){
                    args->put_Cancel(TRUE);
                    BOOL clicked=FALSE;
                    args->get_IsUserInitiated(&clicked);
                    if(clicked&&(target==steamProfile||target==L"https://www.epicgames.com/store/eula?lang=en-US"))
                        ShellExecuteW(mainWindow,L"open",uri,nullptr,nullptr,SW_SHOWNORMAL);
                }
                CoTaskMemFree(uri);
                return S_OK;
            }).Get(),&token);
        view->add_WebMessageReceived(Callback<ICoreWebView2WebMessageReceivedEventHandler>(
            [](auto*,ICoreWebView2WebMessageReceivedEventArgs* args)->HRESULT{
                LPWSTR data=nullptr;
                LPWSTR source=nullptr;
                args->get_Source(&source);
                bool trusted=source&&wstring(source)==L"about:blank";
                CoTaskMemFree(source);
                if(!trusted)return S_OK;
                if(SUCCEEDED(args->get_WebMessageAsJson(&data))&&data){
                    try{command(Json::parse(utf8(data)));}
                    catch(exception& e){message=e.what();changed=true;}
                    SetTimer(mainWindow,1,100,nullptr);
                    CoTaskMemFree(data);
                }
                return S_OK;
            }).Get(),&token);
        view->NavigateToString(dashboardHtml().c_str());
        return;
    }
    s.identity=field(preferences(s.account),"identity");
    s.confirmSession=s.game.empty()||sql("SELECT 1 FROM confirmed_signins WHERE account=?",{s.account}).empty();
    auto dates=sql("SELECT dob FROM age_preferences WHERE account=?",{s.account});
    s.consent=!sql("SELECT 1 FROM free_checkout_consent WHERE account=?",{s.account}).empty();
    view->add_NavigationCompleted(Callback<ICoreWebView2NavigationCompletedEventHandler>(
        [&s,keep=s.shared_from_this()](auto*,ICoreWebView2NavigationCompletedEventArgs* args)->HRESULT{
            if(s.closed)return S_OK;
            COREWEBVIEW2_WEB_ERROR_STATUS error{};
            args->get_WebErrorStatus(&error);
            if(error==COREWEBVIEW2_WEB_ERROR_STATUS_OPERATION_CANCELED)return S_OK;
            ComPtr<ICoreWebView2NavigationCompletedEventArgs2> details;
            s.webError=int(error);s.httpStatus=0;
            if(SUCCEEDED(args->QueryInterface(IID_PPV_ARGS(&details))))details->get_HttpStatusCode(&s.httpStatus);
            s.trace("navigation http="+to_string(s.httpStatus)+" error="+to_string(s.webError));
            return S_OK;
        }).Get(),&token);
    if(!dates.empty()&&regex_match(dates[0][0],regex("[0-9]{4}-[0-9]{2}-[0-9]{2}")))
        s.birth=Json(dates[0][0]).dump();
    ComPtr<ICoreWebView2_4> extended;
    if(FAILED(view.As(&extended))){s.recover("Update WebView2 to open checkout");return;}
    extended->add_FrameCreated(Callback<ICoreWebView2FrameCreatedEventHandler>(
        [&s,keep=s.shared_from_this()](auto*,ICoreWebView2FrameCreatedEventArgs* args)->HRESULT{
            if(s.closed)return S_OK;
            ComPtr<ICoreWebView2Frame> frame;
            ComPtr<ICoreWebView2Frame2> target;
            if(SUCCEEDED(args->get_Frame(&frame))&&SUCCEEDED(frame.As(&target)))s.frames.push_back(target);
            return S_OK;
        }).Get(),&token);
    identityWarnings.erase(s.account);
    s.progress("Checking saved Epic sign-in…");
    s.navigate("https://store.epicgames.com/free-games?lang=en-US");
}

void openView(Session& session,filesystem::path folder){
    auto failure=[&session](){
        if(session.hwnd==mainWindow)MessageBoxW(mainWindow,L"Could not start WebView2.",L"Epic Freebie Grabber",MB_OK);
        if(session.automatic)session.recover();
        else session.finish("WebView2 could not open this profile.");
    };
    auto hr=CreateCoreWebView2EnvironmentWithOptions(nullptr,folder.c_str(),nullptr,
        Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
        [&session,failure,keep=session.shared_from_this()](HRESULT status,ICoreWebView2Environment* env)->HRESULT{
            if(session.closed)return S_OK;
            if(FAILED(status)||!env){failure();return S_OK;}
            auto result=env->CreateCoreWebView2Controller(session.hwnd,
                Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                [&session,failure,keep=session.shared_from_this()](HRESULT code,ICoreWebView2Controller* controller)->HRESULT{
                    if(session.closed)return S_OK;
                    if(FAILED(code)||!controller){failure();return S_OK;}
                    session.controller=controller;
                    controller->put_IsVisible(TRUE);
                    controller->get_CoreWebView2(&session.view);
                    resize(session);
                    try{setup(session);}catch(const exception& e){
                        if(session.automatic)session.recover("Unable to initialize the store");
                        else session.finish(e.what());
                    }
                    return S_OK;
                }).Get());
            if(FAILED(result))failure();
            return S_OK;
        }).Get());
    if(FAILED(hr))failure();
}
