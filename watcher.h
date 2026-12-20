#pragma once
#include "dashboard.h"
#include "checkout.h"

struct Session : enable_shared_from_this<Session> {
    string account;
    Json game;
    HWND hwnd{};
    ComPtr<ICoreWebView2Controller> controller;
    ComPtr<ICoreWebView2> view;
    vector<ComPtr<ICoreWebView2Frame2>> frames;
    bool busy=false, opened=false, submitted=false, auth=false, closed=false;
    bool redirected=false, checking=true, remembered=false;
    bool automatic=false, verifyOnly=false, consent=false;
    time_t sentAt=0;
    int guests=0, attempts=0, returns=0;
    wstring last, paymentState;
    string birth="null";
    time_t started=time(nullptr);
    void show(string reason);
    void progress(string reason);
    void recover();
    void verify();
    void navigate(string url){
        started=time(nullptr);
        frames.clear();
        if(FAILED(view->Navigate(wide(url).c_str())))recover();
    }
    void finish(string reason);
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
int retrySeconds(unsigned failuresSoFar){
    return min(900,30 << min(failuresSoFar,5u));
}
Json catalog=Json::object();
string message="Checking Epic’s catalog…";
time_t nextCheck=0;
bool changed=true;
vector<Row> accounts(){
    return sql("SELECT name,country,EXISTS(SELECT 1 FROM automatic_claims WHERE account=name) FROM accounts ORDER BY name");
}
bool claimed(string name,string slug){
    return !sql("SELECT 1 FROM claims WHERE account=? AND slug=?",{name,slug}).empty();
}
void render(){
    auto& main=*windows.at(mainWindow);
    if(!main.view)return;
    Json profiles=Json::array();
    for(auto& a:accounts()){
        Json history=Json::array();
        for(auto& c:sql("SELECT c.slug,coalesce(d.title,c.slug),coalesce(d.mystery,0) FROM claims c LEFT JOIN claim_details d USING(account,slug) WHERE c.account=? ORDER BY c.rowid DESC",{a[0]}))
            history.push_back({{"slug",c[0]},{"title",c[1]},{"mystery",c[2]=="1"}});
        auto job=jobs[a[0]];
        profiles.push_back({{"name",a[0]},{"country",a[1]},{"auto",a[2]=="1"},{"claims",history},
            {"status",statuses[a[0]]},{"busy",job!=nullptr},{"job",job?field(job->game,"slug"):""}});
    }
    Json data={{"accounts",profiles},{"catalog",catalog},{"message",message}};
    main.view->PostWebMessageAsJson(wide(data.dump()).c_str());
    changed=false;
}
void Session::progress(string reason){
    if(statuses[account]!=reason){statuses[account]=reason;changed=true;}
}
void Session::show(string reason){
    if(closed)return;
    if(statuses[account]!=reason){statuses[account]=reason;changed=true;}
    if(!IsWindowVisible(hwnd))ShowWindow(hwnd,SW_SHOW);
}
void Session::finish(string reason){
    if(closed)return;
    statuses[account]=reason;
    closed=true;
    PostMessage(hwnd,WM_CLOSE,0,0);
    changed=true;
}
void Session::recover(){
    if(closed)return;
    if(!automatic||submitted||verifyOnly||opened||auth){
        show("Check the Epic window. Automatic retries are paused.");
        return;
    }
    auto key=make_pair(account,field(game,"slug"));
    auto delay=retrySeconds(failures[key]++);
    retry[key]=time(nullptr)+delay;
    finish("Store load failed. Retrying in "+to_string(delay)+" seconds.");
}
void Session::verify(){
    if(closed||verifyOnly||!submitted)return;
    verifyOnly=true;
    opened=false;
    progress("Checking library ownership with Epic…");
    navigate("https://store.epicgames.com"+field(game,"path")+"?lang=en-US");
}
void Session::owned(){
    try {
        record(account,game);
        finish(field(game,"title")+" is in your library.");
    } catch(exception& e){show(e.what());}
}
void Session::inspectPayment(){
    if(frames.empty())return;
    auto source=wide("("+string(paymentScript)+")("+game.dump()+",false,"+(consent?"true":"false")+")");
    for(auto frame:frames){
        frame->ExecuteScript(source.c_str(),Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
            [this,frame,keep=shared_from_this()](HRESULT hr,LPCWSTR value)->HRESULT{
                if(closed||FAILED(hr)||!value)return S_OK;
                wstring state=value;
                if(state!=L"\"wait\""&&state!=paymentState&&state.size()<32){
                    paymentState=state;
                    ofstream(home/L".epic-watcher.log",ios::app)<<time(nullptr)<<" checkout "<<utf8(state)<<endl;
                }
                if(state==L"\"confirm\"")show("Confirm your account in Epic to continue checkout.");
                if(state==L"\"check-terms\"")show("Review the terms in Epic. Automatic confirmation is paused.");
                if(state==L"\"receipt\""){verify();return S_OK;}
                if(state==L"\"ready\""&&!submitted&&!verifyOnly&&opened&&!auth&&time(nullptr)<game.at("end").get<time_t>()){
                    try{
                        if(!reserveOrder(account,game,time(nullptr))){
                            verifyOnly=true;
                            show("An order is pending. Check your library in Epic.");
                            return S_OK;
                        }
                    }catch(const exception& e){show(e.what());return S_OK;}
                    submitted=true;
                    sentAt=started=time(nullptr);
                    progress("Waiting for Epic to confirm the order…");
                    auto script=wide("("+string(paymentScript)+")("+game.dump()+",true,"+(consent?"true":"false")+")");
                    frame->ExecuteScript(script.c_str(),Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
                        [this,keep=shared_from_this()](HRESULT result,LPCWSTR response)->HRESULT{
                            if(FAILED(result)||!response||wstring(response)!=L"\"sent\"")
                                show("Check the order in Epic. Submission was not confirmed.");
                            else ofstream(home/L".epic-watcher.log",ios::app)<<time(nullptr)<<" checkout sent"<<endl;
                            return S_OK;
                        }).Get());
                }
                return S_OK;
            }).Get());
    }
}
void Session::poll(){
    if(closed)return;
    const auto elapsed=time(nullptr)-started;
    if(!game.empty()&&time(nullptr)>=game.at("end").get<time_t>()){
        finish(submitted||verifyOnly?"Giveaway ended. Check Epic’s library for the order.":"Giveaway ended.");
        return;
    }
    if(automatic&&!opened&&!auth&&!verifyOnly&&!submitted&&elapsed>45&&
       (!view||busy||last.empty()||last==L"\"wait\""||last==L"null"||last==L"\"product\"")){
        recover();return;
    }
    if(busy||!view)return;
    if(submitted&&!verifyOnly&&time(nullptr)-sentAt>90){
        show("Order unconfirmed. Check Epic before closing this window.");
    }
    if(time(nullptr)-started>25&&!IsWindowVisible(hwnd))
        show("Epic needs attention. Check the store window.");
    auto source=wide("("+string(productScript)+")("+game.dump()+","+(!verifyOnly&&!auth&&!opened&&!submitted&&attempts<2?"true":"false")+","+
        (last.starts_with(L"\"age")&&!submitted?birth:"null")+","+(!remembered&&!submitted&&!game.empty()?"true":"false")+")");
    busy=true;
    auto hr=view->ExecuteScript(source.c_str(),Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
        [this,keep=shared_from_this()](HRESULT result,LPCWSTR value)->HRESULT{
            busy=false;
            if(closed||FAILED(result)||!value)return S_OK;
            wstring state=value;
            try {
                if(state!=last){
                    last=state;
                    if(state.size()<32)ofstream(home/L".epic-watcher.log",ios::app)<<time(nullptr)<<" "<<hwnd<<" "<<utf8(state.c_str())<<endl;
                }
                if(state!=L"\"guest\"")guests=0;
                if(state==L"\"signed\""){
                    if(submitted||(!checking&&!auth&&time(nullptr)-started<6))return S_OK;
                    sql("INSERT OR IGNORE INTO confirmed_signins VALUES(?)",{account});
                    if(game.empty()){
                        for(auto& [key,when]:retry)if(key.first==account)when=0;
                        finish("Epic sign-in confirmed.");
                    }else if(returns<3){
                        ++returns;
                        checking=auth=opened=false;
                        progress("Signed in. Checking "+field(game,"title")+"…");
                        navigate("https://store.epicgames.com"+field(game,"path")+"?lang=en-US");
                    }else show("Epic redirected away from the game. Check the store window.");
                } else if(state==L"\"guest\""&&!submitted){
                    if(++guests==4){
                        if(redirected)show("Epic still shows this profile as signed out. Sign in in the store window.");
                        else{
                            redirected=auth=true;
                            progress("Opening Epic sign-in…");
                            navigate("https://www.epicgames.com/id/login?redirectUrl=https%3A%2F%2Fstore.epicgames.com%2Ffree-games%3Flang%3Den-US");
                        }
                    }
                } else if(state==L"\"remembered\""){
                    remembered=auth=true;
                    progress("Signing in with this profile’s saved Epic account…");
                } else if(state==L"\"login\""){
                    auth=true;
                    show("Complete sign-in or account confirmation in Epic.");
                } else if(state.starts_with(L"\"age")&&birth!="null"&&state!=L"\"age-manual\""){
                    progress("Completing Epic’s age check…");
                } else if(state.starts_with(L"\"age")){
                    show("Epic requires your date of birth. Complete the age check in this account’s store window. Claiming will resume automatically.");
                } else if(state==L"\"confirm\""){
                    show("Confirm your account in Epic to continue checkout.");
                } else if(state==L"\"owned\"")owned();
                else if(state==L"\"receipt\"")verify();
                else if(state==L"\"product\""&&submitted&&!verifyOnly&&time(nullptr)-sentAt>12)verify();
                else if(state==L"\"product\""&&verifyOnly&&time(nullptr)-started>12)
                    show("An earlier order is unconfirmed. Check Epic’s library. No second order will be sent.");
                else if(state==L"\"product\""&&auth&&!submitted){
                    auth=false;opened=false;started=time(nullptr);
                } else if(state==L"\"product\""&&opened&&!submitted&&time(nullptr)-started>20){
                    if(attempts<2)opened=false;
                    else if(paymentState.empty()&&automatic){opened=false;recover();}
                    else show("Epic did not confirm the order. Check the store window.");
                } else if(state==L"\"opened\""||state==L"\"checkout\""){
                    if(state==L"\"opened\""){++attempts;started=time(nullptr);progress("Opening checkout…");}
                    auth=false;opened=true;
                    inspectPayment();
                }
            } catch(exception& e){show(e.what());}
            return S_OK;
        }).Get());
    if(FAILED(hr))busy=false;
}
void start(string name,Json game,bool visible);
void command(const Json& cmd){
    auto action=field(cmd,"action"),name=field(cmd,"account");
    changed=true;
    if(action=="ready")return;
    if(action=="refresh"){nextCheck=0;return;}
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
        if(action=="toggle"){
            sql(cmd.value("enabled",false)?"INSERT OR IGNORE INTO automatic_claims VALUES(?)":"DELETE FROM automatic_claims WHERE account=?",{name});
            if(auto job=jobs[name];!cmd.value("enabled",false)&&job&&job->automatic&&!job->submitted)
                job->finish("Auto-claim paused.");
            if(cmd.value("enabled",false)){
                for(auto& [key,when]:retry)if(key.first==name)when=0;
                nextCheck=0;
            }
        } else if(!jobs[name]){
            if(action=="login")start(name,Json::object(),true);
            if(action=="claim"&&!requests.contains(a[1]))for(auto& g:catalog[a[1]]["games"])
                if(field(g,"slug")==field(cmd,"slug")&&!claimed(name,g["slug"]))start(name,g,true);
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
                if(!uri||(!wstring(uri).starts_with(L"data:text/html")&&wstring(uri)!=L"about:blank"))args->put_Cancel(TRUE);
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
        view->NavigateToString(dashboard);
        return;
    }
    auto dates=sql("SELECT dob FROM age_preferences WHERE account=?",{s.account});
    s.consent=!sql("SELECT 1 FROM free_checkout_consent WHERE account=?",{s.account}).empty();
    if(!dates.empty()&&regex_match(dates[0][0],regex("[0-9]{4}-[0-9]{2}-[0-9]{2}")))
        s.birth=Json(dates[0][0]).dump();
    ComPtr<ICoreWebView2_4> extended;
    if(FAILED(view.As(&extended))){s.finish("Update WebView2 to open checkout.");return;}
    extended->add_FrameCreated(Callback<ICoreWebView2FrameCreatedEventHandler>(
        [&s,keep=s.shared_from_this()](auto*,ICoreWebView2FrameCreatedEventArgs* args)->HRESULT{
            if(s.closed)return S_OK;
            ComPtr<ICoreWebView2Frame> frame;
            ComPtr<ICoreWebView2Frame2> target;
            if(SUCCEEDED(args->get_Frame(&frame))&&SUCCEEDED(frame.As(&target)))s.frames.push_back(target);
            return S_OK;
        }).Get(),&token);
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
                    try{setup(session);}catch(const exception& e){session.finish(e.what());}
                    return S_OK;
                }).Get());
            if(FAILED(result))failure();
            return S_OK;
        }).Get());
    if(FAILED(hr))failure();
}
