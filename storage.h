#pragma once
// Only the UI thread touches SQLite. HTTP workers return catalog data by value.
Json preferences(const string& profile){
    auto rows=sql("SELECT options FROM options_v2 WHERE profile=?",{profile});
    return rows.empty()?Json::object():Json::parse(rows.front()[0]);
}
void saveOptions(const string& profile,const Json& value){
    sql("INSERT OR REPLACE INTO options_v2 VALUES(?,?)",{profile,value.dump()});
}
void activity(const string& profile,const string& slug,const string& event){
    sql("INSERT INTO activity_v2(stamp,profile,slug,event) VALUES(?,?,?,?)",
        {to_string(time(nullptr)),profile,slug,event});
    sql("DELETE FROM activity_v2 WHERE id <= (SELECT max(id)-500 FROM activity_v2)");
}
void checkpoint(const string& name){
    if(!libraries.contains(name))return;
    const auto& s=libraries.at(name);
    Json data={{"offset",s.offset},{"complete",s.complete},{"pace",s.pace},{"skipped",s.skipped},
        {"refresh",s.refresh},{"seen",s.seen},{"queue",s.queue},{"saved",time(nullptr)}};
    sql("INSERT OR REPLACE INTO scans_v2 VALUES(?,?)",{name,data.dump()});
}
void rememberJob(const string& name,const Json& g,string state,time_t now,time_t due=0,int attempts=0,string reason=""){
    if(g.empty()||isScan(g))return;
    sql("INSERT OR REPLACE INTO jobs_v2 VALUES(?,?,?,?,?,?,?,?,?,?)",
        {name,g.at("slug"),to_string(g.at("start").get<time_t>()),to_string(g.at("end").get<time_t>()),
         g.dump(),state,to_string(due),to_string(attempts),to_string(now),reason});
}
void restoreQueue(time_t now){
    for(auto& row:sql("SELECT profile,checkpoint FROM scans_v2 JOIN free_library ON profile=account")){
        try{
            auto data=Json::parse(row[1]);
            if(data.at("saved").get<time_t>()+dailyRefresh<=now)continue;
            FreeGameScan s;
            data.at("offset").get_to(s.offset);
            data.at("complete").get_to(s.complete);
            data.at("refresh").get_to(s.refresh);
            data.at("pace").get_to(s.pace);
            data.at("skipped").get_to(s.skipped);
            data.at("seen").get_to(s.seen);
            data.at("queue").get_to(s.queue);
            erase_if(s.queue,[&](const Json& g){
                return claimed(row[0],g.at("slug"))||g.at("end").get<time_t>()<=now;
            });
            libraries[row[0]]=move(s);
        }catch(const Json::exception&){activity(row[0],"","Discarded an invalid catalog checkpoint");}
    }
    for(auto& r:sql("SELECT profile,slug,due,attempts FROM jobs_v2 WHERE ends>? AND state IN ('retry','pending')",{to_string(now)})){
        OfferKey key{r[0],r[1]};
        failures[key]=stoul(r[3]);
        if(stoll(r[2])>now)retry[key]=stoll(r[2]);
    }
}
string normalized(string s){
    for(char& c:s)if(c>='A'&&c<='Z')c+=32;
    return s;
}
bool listed(const string& list,const string& value){
    if(value.empty())return false;
    istringstream input(list);
    string item;
    while(getline(input,item,',')){
        auto first=item.find_first_not_of(" \t\r\n");
        if(first!=string::npos&&normalized(item.substr(first,item.find_last_not_of(" \t\r\n")-first+1))==normalized(value))return true;
    }
    return false;
}
string exclusion(const string& profile,const Json& g,const Json& opts){
    if(isScan(g))return "";
    string skip=field(opts,"exclude");
    if(listed(skip,field(g,"slug"))||listed(skip,field(g,"title")))return "Excluded title";
    if(g.value("addon",false)){
        if(!opts.value("dlc",false))return "Add-ons disabled";
        if(field(g,"base").empty()||!claimed(profile,field(g,"base")))return "Base game ownership needs review";
    }
    if(!fromBrowse(g))return "";
    if(g.value("sample",false)&&!opts.value("samples",false))return "Demo or trial";
    if(g.contains("genres")) {
        bool included=field(opts,"include").empty();
        for(auto& genre:g["genres"]){
            if(listed(field(opts,"excludeGenres"),genre.get<string>()))return "Excluded genre";
            if(listed(field(opts,"include"),genre.get<string>()))included=true;
        }
        if(!included)return "Outside selected genres";
    }
    return "";
}
bool atLimit(const string& name,const Json& opts,time_t now){
    int cap=opts.value("limit",0);
    if(cap<=0)return false;
    tm today{};
    localtime_s(&today,&now);
    today.tm_hour=today.tm_min=today.tm_sec=0;today.tm_isdst=-1;
    auto start=mktime(&today);
    int count=0;
    for(auto& r:sql("SELECT game FROM ownership_v2 WHERE profile=? AND source='claimed' AND stamp>=?",{name,to_string(start)}))
        if(fromBrowse(Json::parse(r[0]))&&++count>=cap)return true;
    return false;
}
Json profileData(const string& name){
    Json history=Json::array(),pendingList=Json::array(),events=Json::array(),planned=Json::array();
    auto opts=preferences(name);
    for(auto& c:sql("SELECT c.slug,coalesce(d.title,c.slug),coalesce(d.mystery,0),v.stamp,v.source,v.game FROM claims c LEFT JOIN claim_details d USING(account,slug) LEFT JOIN ownership_v2 v ON v.profile=c.account AND v.slug=c.slug WHERE c.account=? ORDER BY c.rowid DESC",{name})){
        auto g=c[5].empty()?Json::object():Json::parse(c[5]);
        g["slug"]=c[0];g["title"]=c[1];g["mystery"]=c[2]=="1";
        g["stamp"]=c[3].empty()?0:stoll(c[3]);g["source"]=c[4].empty()?"legacy":c[4];
        history.push_back(g);
    }
    for(auto& c:sql("SELECT p.slug,o.created FROM pending_orders p LEFT JOIN orders_v2 o ON p.account=o.profile AND p.slug=o.slug WHERE p.account=?",{name}))
        pendingList.push_back({{"slug",c[0]},{"stamp",c[1]}});
    for(auto& c:sql("SELECT stamp,slug,event FROM activity_v2 WHERE profile=? ORDER BY id DESC LIMIT 80",{name}))
        events.push_back({{"stamp",stoll(c[0])},{"slug",c[1]},{"event",c[2]}});
    for(auto& c:sql("SELECT game,state,due,reason,updated FROM jobs_v2 WHERE profile=? ORDER BY updated DESC",{name}))
        planned.push_back({{"game",Json::parse(c[0])},{"state",c[1]},{"due",stoll(c[2])},{"reason",c[3]},{"updated",stoll(c[4])}});
    Json preview=Json::array();
    if(libraries.contains(name))for(auto& g:libraries.at(name).queue){
        auto why=exclusion(name,g,opts);
        preview.push_back({{"title",g.at("title")},{"slug",g.at("slug")},{"reason",why}});
    }
    opts.erase("identity");
    return {{"claims",history},{"options",opts},{"pending",pendingList},{"events",events},{"queue",planned},{"preview",preview},
            {"limited",atLimit(name,opts,time(nullptr))}};
}
