#pragma once

// This queue belongs to one profile. The regular promotion feed always goes first.
// Rebuild it from the storefront after a restart. Ownership and pending orders
// remain in SQLite, even when the user turns off catalog claims.
constexpr auto scanSlug="@free-catalog";
constexpr int pageSize=40;
constexpr int dailyRefresh=24*60*60;
constexpr int betweenTitles=20;
bool fromBrowse(const Json& g){
    return g.is_object()&&g.value("catalogGame",false);
}
bool isScan(const Json& g){return field(g,"slug")==scanSlug;}
string storeUrl(const Json& game){
    if(isScan(game))
        return "https://store.epicgames.com/browse?lang=en-US&sortBy=currentPrice&sortDir=ASC&category=Game&priceTier=tierFree&count=40&start="+
            to_string(game.at("offset").get<int>());
    return "https://store.epicgames.com"+field(game,"path")+"?lang=en-US";
}
bool includeFree(const string& account){
    return !sql("SELECT 1 FROM free_library WHERE account=?",{account}).empty();
}

struct FreeGameScan {
    int offset=0,skipped=0;
    bool complete=false;
    time_t refresh=0,pace=0;
    set<string> seen;
    vector<Json> queue;
    Json page(time_t now)const{
        return {{"slug",scanSlug},{"path","/browse"},{"title","Free game catalog"},
                {"start",now},{"end",now+dailyRefresh},{"offset",offset},{"catalogGame",true}};
    }
    void append(const string& account,const Json& data,time_t now){
        if(data.at("offset")!=offset||!data.at("items").is_array()||data["items"].size()>pageSize||
           !data.at("more").is_boolean())throw runtime_error("Unexpected catalog page");
        static const regex valid("[A-Za-z0-9][A-Za-z0-9_-]{0,199}");
        set<string> owned;
        for(auto& row:sql("SELECT slug FROM claims WHERE account=?",{account}))owned.insert(row[0]);
        for(auto& item:data["items"]){
            auto slug=field(item,"slug"),title=field(item,"title");
            if(!regex_match(slug,valid)||title.empty()||title.size()>512||!seen.insert(slug).second)continue;
            if(owned.contains(slug))continue;
            queue.push_back({{"slug",slug},{"title",title},{"path","/p/"+slug},
                {"start",now},{"end",now+dailyRefresh},{"mystery",false},{"catalogGame",true},{"sample",item.value("sample",false)}});
            if(item.contains("genres")&&item["genres"].is_array())queue.back()["genres"]=item["genres"];
        }
        offset+=pageSize;
        complete=!data.at("more").get<bool>();
        if(complete)refresh=now+dailyRefresh;
    }
    void remove(const string& slug){
        erase_if(queue,[&](const Json& g){return field(g,"slug")==slug;});
    }
    string summary()const{
        if(!offset)return "Waiting to scan Epic’s free game catalog.";
        auto line=to_string(seen.size())+" found · "+to_string(queue.size())+" queued";
        if(skipped)line+=" · "+to_string(skipped)+" skipped";
        if(complete&&queue.empty())line+=" · Scan complete";
        return line;
    }
};
map<string,FreeGameScan> libraries;
