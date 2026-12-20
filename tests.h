#pragma once
int selfTest(){
    database=L":memory:";
    try{
        initDatabase();
        sql("INSERT INTO accounts VALUES('a','IN'),('b','IN')");
        auto require=[](bool ok){if(!ok)throw runtime_error("Invariant failed");};
        auto now=timestamp("2026-01-01T00:00:00Z");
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
        auto active=parse(items,"IN",now);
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
        require(retrySeconds(0)==30&&retrySeconds(1)==60&&retrySeconds(100)==900);
        sqlite3_close(db);
        return 0;
    }catch(...){return 1;}
}
