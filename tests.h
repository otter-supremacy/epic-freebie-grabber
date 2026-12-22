#pragma once
int selfTest(){
    database=L":memory:";
    try{
        initDatabase();
        sql("INSERT INTO accounts VALUES('a','IN'),('b','IN')");
        auto require=[](bool ok){if(!ok)throw runtime_error("Invariant failed");};
        auto now=timestamp("2026-01-01T00:00:00Z");
        RestartBudget budget;
        require(budget.retry(5000)&&budget.retry(5000)&&budget.retry(5000)&&!budget.retry(5000));
        require(budget.retry(900000));
        auto offer=Json::parse(R"({
          "title":"Example","productSlug":"example","offerType":"BASE_GAME",
          "price":{"totalPrice":{"discountPrice":0}},
          "promotions":{"promotionalOffers":[{"promotionalOffers":[{
            "startDate":"2026-01-01T00:00:00Z","endDate":"2026-01-02T00:00:00Z",
            "discountSetting":{"discountType":"PERCENTAGE","discountPercentage":0}
          }]}]}
        })");
        auto bad=offer,paid=offer,addon=offer,teaser=offer;
        bad["promotions"]["promotionalOffers"][0]=nullptr;
        paid["productSlug"]="paid";paid["price"]["totalPrice"]["discountPrice"]=1;
        addon["productSlug"]="extra";addon["categories"]=Json::parse(R"([{"path":"addons"}])");
        teaser["title"]="Mystery Game";
        teaser["promotions"]["upcomingPromotionalOffers"]=offer["promotions"]["promotionalOffers"];
        auto items=Json::array({teaser,bad,paid,addon,offer,offer});
        auto before=parse(items,"IN",now-1);
        require(before["games"].empty()&&before["next"]==now);
        require(catalogDeadline(before,now-1)==now);
        // A newer teaser replaced today's before the free price propagated.
        for(auto delay:{1,6,11,51,121}){
            auto empty=parse(Json::array(),"IN",now+delay);
            require(empty["awaiting"]==true&&catalogDeadline(empty,now+delay)==now+delay+5);
        }
        require(parse(Json::array(),"IN",now+180)["awaiting"]==false);
        require(parse(Json::array(),"US",now+1)["awaiting"]==false);
        auto active=parse(items,"IN",now);
        require(active["awaiting"]==false&&catalogDeadline(active,now)==now+60);
        Session testSession;
        testSession.last=L"\"guest\"";
        require(!testSession.canGet());
        auto& login=testSession.login;
        for(int i=0;i<5;i++)require(login.guest()==GuestStep::wait);
        require(login.guest()==GuestStep::login);
        testSession.auth=testSession.opened=true;
        testSession.attempts=2;
        testSession.resetAfterLogin();
        require(!testSession.canGet());
        for(int i=0;i<11;i++)require(login.guest()==GuestStep::wait);
        require(login.guest()==GuestStep::reload);
        for(int i=0;i<11;i++)require(login.guest()==GuestStep::wait);
        require(login.guest()==GuestStep::retry);
        testSession.last=L"\"product\"";
        require(testSession.canGet());
        testSession.verifyOnly=true;
        require(!testSession.canGet());
        testSession.verifyOnly=false;testSession.submitted=true;
        require(!testSession.canGet());
        require(active["games"].size()==1&&active["invalid"]==1);
        require(parse(items,"IN",now+86400)["games"].empty());
        auto game=active["games"][0];
        require(game["slug"]=="example"&&!reserveOrder("a",game,now+86400));
        require(reserveOrder("a",game,now)&&!reserveOrder("a",game,now));
        require(pending("a","example",now)&&!pending("b","example",now));
        require(!pending("a","example",now+86400));
        record("a",game);record("a",game);
        require(!pending("a","example",now)&&claimed("a","example")&&!claimed("b","example"));
        require(sql("SELECT * FROM claim_details").size()==1);
        require(retrySeconds(0)==15&&retrySeconds(1)==30&&retrySeconds(100)==300);
        require(nextAttempt(now,now+40,6,false)==now+20);
        require(nextAttempt(now,now+600,0,true)==now+120);
        // Real queue selection with an isolated database and a fake window launcher.
        sql("INSERT INTO accounts VALUES('disabled','IN')");
        sql("INSERT INTO automatic_claims VALUES('a'),('b')");
        catalog["IN"]=active;
        vector<string> launches;
        auto launch=[&](string name,const Json& g,bool visible){
            require(!visible);
            launches.push_back(name+"/"+field(g,"slug"));
        };
        runQueue(now-1,launch);
        require(launches.empty());
        runQueue(now,launch);
        require(launches==vector<string>{"b/example"});
        launches.clear();
        jobs["b"]=&testSession;
        runQueue(now+1,launch);
        jobs.clear();
        retry[{"b","example"}]=now+20;
        runQueue(now+19,launch);
        require(launches.empty());
        // Opening the store is not proof of ownership. A timed-out recheck must run again.
        verifyCurrent=true;
        runQueue(now+1,launch);
        retry[{"a","example"}]=now+16;
        runQueue(now+15,launch);
        runQueue(now+16,launch);
        require(launches==vector<string>{"a/example","a/example"});
        launches.clear();
        verifiedProfiles.insert("a");
        runQueue(now+17,launch);
        require(launches.empty());
        verifyCurrent=false;
        auto second=game;
        second["slug"]="second";
        catalog["IN"]["games"].push_back(second);
        runQueue(now+19,launch);
        require(launches==vector<string>{"a/second","b/second"});
        launches.clear();
        runQueue(now+20,launch);
        require(launches==vector<string>{"a/second","b/example"});
        launches.clear();
        runQueue(now+86400,launch);
        require(launches.empty());
        require(!reserveOrder("a",game,now)&&!reserveOrder("b",game,now-1));
        require(reserveOrder("b",game,now));
        releaseUnsent("b",game);
        require(reserveOrder("b",game,now)&&!reserveOrder("b",game,now+1));
        Session stalled;
        stalled.game=game;stalled.automatic=true;stalled.started=now;
        stalled.busy=true;stalled.scriptStarted=now;
        require(stalled.recovery(now+36)==Recovery::retry);
        stalled.busy=false;
        stalled.auth=true;
        require(stalled.recovery(now+61)==Recovery::retry);
        stalled.last=L"\"login\"";
        require(stalled.recovery(now+120)==Recovery::wait);
        stalled.auth=false;stalled.last=L"\"checkout\"";stalled.opened=true;
        stalled.paymentState=L"\"review\"";
        require(stalled.recovery(now+66)==Recovery::retry);
        stalled.paymentState=L"\"check-terms\"";
        require(stalled.recovery(now+66)==Recovery::wait);
        stalled.paymentState=L"\"check-price\"";
        require(stalled.recovery(now+66)==Recovery::attention);
        stalled.submitted=true;stalled.sentAt=now;
        require(stalled.recovery(now+89)==Recovery::wait);
        require(stalled.recovery(now+90)==Recovery::verify);
        stalled.paymentState=L"\"security\"";
        require(stalled.recovery(now+120)==Recovery::wait);
        stalled.paymentState.clear();stalled.submitted=false;stalled.verifyOnly=true;
        require(stalled.recovery(now+50)==Recovery::retry);
        require(!stalled.canGet()&&!stalled.canStartStoreLogin());
        require(!reserveOrder("b",game,now+51));
        sqlite3_close(db);
        return 0;
    }catch(...){return 1;}
}
