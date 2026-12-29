#pragma once
#define NOMINMAX
#include <windows.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <winsqlite/winsqlite3.h>
#include <epic-json.hpp>
#include <filesystem>
#include <fstream>
#include <future>
#include <regex>
#include <set>
#include <ctime>
#include <algorithm>
#include <sstream>

using namespace std;
using Json = nlohmann::json;
using namespace nlohmann::literals;
using Row = vector<string>;
inline sqlite3* db;
inline filesystem::path home = _wgetenv(L"USERPROFILE");
inline filesystem::path database = home / L".epic-free-games.sqlite3";

wstring wide(const string& s) {
    wstring out(MultiByteToWideChar(CP_UTF8,0,s.data(),int(s.size()),nullptr,0),0);
    MultiByteToWideChar(CP_UTF8,0,s.data(),int(s.size()),out.data(),int(out.size()));
    return out;
}
string utf8(const wstring& s) {
    string out(WideCharToMultiByte(CP_UTF8,0,s.data(),int(s.size()),nullptr,0,nullptr,nullptr),0);
    WideCharToMultiByte(CP_UTF8,0,s.data(),int(s.size()),out.data(),int(out.size()),nullptr,nullptr);
    return out;
}

wstring profileKey(string account) {
    auto name = wide(account);
    CharLowerBuffW(name.data(),DWORD(name.size()));
    string input = utf8(database.wstring()+L"\n"+name);
    unsigned char hash[32];
    if (BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,(PUCHAR)input.data(),ULONG(input.size()),hash,32))
        throw runtime_error("Could not identify the account profile");
    wstring key;
    for(int i=0;i<12;i++) {
        key += L"0123456789abcdef"[hash[i]>>4];
        key += L"0123456789abcdef"[hash[i]&15];
    }
    return key;
}

vector<Row> sql(const char* query, Row args={}) {
    sqlite3_stmt* raw=nullptr;
    if(sqlite3_prepare_v2(db,query,-1,&raw,nullptr)!=SQLITE_OK) throw runtime_error(sqlite3_errmsg(db));
    unique_ptr<sqlite3_stmt,decltype(&sqlite3_finalize)> stmt(raw,sqlite3_finalize);
    int i=1;
    for(auto& arg:args)
        if(sqlite3_bind_text(raw,i++,arg.c_str(),-1,SQLITE_TRANSIENT)!=SQLITE_OK)
            throw runtime_error(sqlite3_errmsg(db));
    vector<Row> rows;
    int rc;
    while((rc=sqlite3_step(raw))==SQLITE_ROW) {
        Row row;
        for(int col=0;col<sqlite3_column_count(raw);col++) {
            auto value=sqlite3_column_text(raw,col);
            row.emplace_back(value ? (const char*)value : "");
        }
        rows.push_back(move(row));
    }
    if(rc!=SQLITE_DONE) throw runtime_error(sqlite3_errmsg(db));
    return rows;
}
void initDatabase() {
    if(sqlite3_open16(database.c_str(),&db)!=SQLITE_OK) throw runtime_error("Cannot open the account database");
    sqlite3_busy_timeout(db,4000);
    sql("PRAGMA foreign_keys=ON");
    sql("BEGIN IMMEDIATE");
    try{
    sql("CREATE TABLE IF NOT EXISTS accounts(name TEXT PRIMARY KEY COLLATE NOCASE,country TEXT NOT NULL)");
    sql("CREATE TABLE IF NOT EXISTS automatic_claims(account TEXT PRIMARY KEY REFERENCES accounts(name))");
    sql("CREATE TABLE IF NOT EXISTS free_library(account TEXT PRIMARY KEY REFERENCES accounts(name))");
    sql("CREATE TABLE IF NOT EXISTS confirmed_signins(account TEXT PRIMARY KEY REFERENCES accounts(name))");
    sql("CREATE TABLE IF NOT EXISTS age_preferences(account TEXT PRIMARY KEY REFERENCES accounts(name),dob TEXT NOT NULL)");
    sql("CREATE TABLE IF NOT EXISTS free_checkout_consent(account TEXT PRIMARY KEY REFERENCES accounts(name))");
    sql("CREATE TABLE IF NOT EXISTS claims(account TEXT REFERENCES accounts(name),slug TEXT,PRIMARY KEY(account,slug))");
    sql("CREATE TABLE IF NOT EXISTS pending_orders(account TEXT REFERENCES accounts(name),slug TEXT,expires INTEGER NOT NULL,PRIMARY KEY(account,slug))");
    sql("CREATE TABLE IF NOT EXISTS claim_details(account TEXT,slug TEXT,title TEXT,mystery INTEGER,PRIMARY KEY(account,slug),FOREIGN KEY(account,slug) REFERENCES claims(account,slug) ON DELETE CASCADE)");
    sql("CREATE TABLE IF NOT EXISTS mystery_slots(country TEXT,starts_at TEXT,ends_at TEXT,offer_id TEXT,PRIMARY KEY(country,starts_at,ends_at,offer_id))");
    sql("CREATE TABLE IF NOT EXISTS options_v2(profile TEXT PRIMARY KEY, options TEXT NOT NULL)");
    sql("CREATE TABLE IF NOT EXISTS scans_v2(profile TEXT PRIMARY KEY, checkpoint TEXT NOT NULL)");
    sql("CREATE TABLE IF NOT EXISTS jobs_v2(profile TEXT,slug TEXT,starts INTEGER,ends INTEGER,game TEXT,state TEXT,due INTEGER,attempts INTEGER,updated INTEGER,reason TEXT,PRIMARY KEY(profile,slug,starts))");
    sql("CREATE INDEX IF NOT EXISTS job_status ON jobs_v2(profile,state,due)");
    sql("CREATE TABLE IF NOT EXISTS orders_v2(profile TEXT,slug TEXT,created INTEGER,sent INTEGER DEFAULT 0,PRIMARY KEY(profile,slug))");
    sql("CREATE TABLE IF NOT EXISTS ownership_v2(profile TEXT,slug TEXT,stamp INTEGER,source TEXT,game TEXT,PRIMARY KEY(profile,slug))");
    sql("CREATE TABLE IF NOT EXISTS activity_v2(id INTEGER PRIMARY KEY,stamp INTEGER,profile TEXT,slug TEXT,event TEXT)");
    sql("COMMIT");
    }catch(...){sql("ROLLBACK");throw;}
}
bool pending(const string& account,const string& slug,time_t now){
    return !sql("SELECT 1 FROM pending_orders WHERE account=? AND slug=? AND expires>?",{account,slug,to_string(now)}).empty();
}
time_t reservationEnd(const Json& game){
    // A catalog refresh is not a new offer. Never retry a possibly submitted
    // free-to-play order just because the locally cached price has expired.
    return game.value("catalogGame",false)?253402300799LL:game.at("end").get<time_t>();
}
bool reserveOrder(const string& account,const Json& game,time_t now){
    auto end=game.at("end").get<time_t>();
    if(now<game.at("start").get<time_t>()||now>=end)return false;
    if(!sql("SELECT 1 FROM claims WHERE account=? AND slug=?",{account,game.at("slug")}).empty())return false;
    sql("BEGIN IMMEDIATE");
    try{
    sql("INSERT INTO pending_orders VALUES(?,?,?) ON CONFLICT(account,slug) DO UPDATE SET expires=excluded.expires WHERE expires<=?",
        {account,game.at("slug"),to_string(reservationEnd(game)),to_string(now)});
    bool reserved=sqlite3_changes(db)==1;
    if(reserved)sql("INSERT OR REPLACE INTO orders_v2 VALUES(?,?,?,0)",{account,game.at("slug"),to_string(now)});
    sql("COMMIT");
    return reserved;
    }catch(...){sql("ROLLBACK");throw;}
}
// Only used when WebView2 reports that it did not dispatch the click script.
// An absent, delayed or ambiguous response must leave the reservation intact.
void releaseUnsent(const string& account,const Json& game){
    sql("DELETE FROM pending_orders WHERE account=? AND slug=? AND expires=?",
        {account,game.at("slug"),to_string(reservationEnd(game))});
    if(sqlite3_changes(db))sql("DELETE FROM orders_v2 WHERE profile=? AND slug=?",{account,game.at("slug")});
}
void record(const string& name,const Json& game) {
    sql("BEGIN IMMEDIATE");
    try {
        sql("INSERT OR IGNORE INTO claims VALUES(?,?)",{name,game.at("slug")});
        if(sqlite3_changes(db)){
            auto result=sql("SELECT sent FROM orders_v2 WHERE profile=? AND slug=?",{name,game.at("slug")});
            string origin=!result.empty()&&result[0][0]=="1"?"claimed":"verified";
            sql("INSERT OR IGNORE INTO ownership_v2 VALUES(?,?,?,?,?)",{name,game.at("slug"),to_string(time(nullptr)),origin,game.dump()});
        }
        sql("DELETE FROM orders_v2 WHERE profile=? AND slug=?",{name,game.at("slug")});
        sql("DELETE FROM jobs_v2 WHERE profile=? AND slug=? AND state NOT IN ('missed','failed')",{name,game.at("slug")});
        sql("INSERT OR IGNORE INTO claim_details VALUES(?,?,?,?)",
            {name,game.at("slug"),game.at("title"),game.at("mystery").get<bool>()?"1":"0"});
        sql("DELETE FROM pending_orders WHERE account=? AND slug=?",{name,game.at("slug")});
        sql("COMMIT");
    } catch(...) {sql("ROLLBACK");throw;}
}

struct Http {
    HINTERNET h;
    explicit Http(HINTERNET value):h(value) {if(!h) throw runtime_error("Connection failed");}
    ~Http(){WinHttpCloseHandle(h);}
};
Json fetch(string region) {
    if(!regex_match(region,regex("[A-Z]{2}"))) throw runtime_error("Invalid country");
    Http client(WinHttpOpen(L"EpicWatcher/1.0",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,nullptr,nullptr,0));
    WinHttpSetTimeouts(client.h,5000,7000,7000,12000);
    Http host(WinHttpConnect(client.h,L"store-site-backend-static-ipv4.ak.epicgames.com",443,0));
    auto path=wide("/freeGamesPromotions?locale=en-US&country="+region+"&allowCountries="+region);
    Http request(WinHttpOpenRequest(host.h,L"GET",path.c_str(),nullptr,nullptr,nullptr,WINHTTP_FLAG_SECURE));
    if(!WinHttpSendRequest(request.h,nullptr,0,nullptr,0,0,0)||!WinHttpReceiveResponse(request.h,nullptr))
        throw runtime_error("Epic catalog request failed");
    DWORD status=0,size=sizeof(status);
    WinHttpQueryHeaders(request.h,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&status,&size,nullptr);
    if(status!=200) throw runtime_error("Epic returned HTTP "+to_string(status));
    auto deadline=GetTickCount64()+30000;
    string data;
    char buffer[16384];
    DWORD count;
    do {
        if(GetTickCount64()>=deadline)throw runtime_error("Catalog download timed out");
        if(!WinHttpReadData(request.h,buffer,sizeof(buffer),&count)) throw runtime_error("Incomplete catalog");
        if(data.size()+count>16*1024*1024)throw runtime_error("Epic catalog exceeds size limit");
        data.append(buffer,count);
    } while(count);
    return Json::parse(data).at("data").at("Catalog").at("searchStore").at("elements");
}
time_t timestamp(string value) {
    tm t{};
    istringstream in(value);
    in>>get_time(&t,"%Y-%m-%dT%H:%M:%S");
    if(in.fail()||(!value.ends_with("Z")&&!value.ends_with("+00:00"))) throw runtime_error("Invalid UTC date");
    return _mkgmtime(&t);
}
string field(const Json& obj,const char* key) {
    return obj.contains(key)&&obj[key].is_string()?obj[key].get<string>():"";
}
string product(const Json& e) {
    static const regex valid("[A-Za-z0-9][A-Za-z0-9_-]*");
    for(auto path:{"/catalogNs/mappings","/offerMappings"}) {
        Json::json_pointer p(path);
        if(!e.contains(p)) continue;
        for(auto& m:e.at(p)) {
            auto slug=field(m,"pageSlug");
            if(field(m,"pageType")=="productHome"&&regex_match(slug,valid)) return slug;
        }
    }
    auto slug=field(e,"productSlug");
    return regex_match(slug,valid)?slug:"";
}
Json parse(const Json& elements,string region,time_t now) {
    if(!elements.is_array()) throw runtime_error("Invalid Epic catalog");
    Json games=Json::array();
    set<string> seen;
    time_t next=0;
    size_t invalid=0;
    for(auto& e:elements) try {
        string title=field(e,"title"),slug=product(e),kind=field(e,"offerType");
        bool teaser=title.starts_with("Mystery Game");
        set<string> tags;
        if(e.contains("categories")) for(auto& c:e["categories"]) tags.insert(field(c,"path"));
        bool vaulted=tags.contains("freegames/vaulted");
        bool game=kind=="BASE_GAME"||kind=="EDITION"||kind=="BUNDLE"||
            (kind=="OTHERS"&&tags.contains("games")&&(vaulted||tags.contains("freegames")));
        bool addon=kind=="DLC"||kind=="ADD_ON";
        if(!teaser&&((!game&&!addon)||title.empty()||slug.empty()||(tags.contains("addons")&&!addon)||
            !e.contains("/price/totalPrice/discountPrice"_json_pointer)||
            e.at("/price/totalPrice/discountPrice"_json_pointer)!=0)) continue;
        if(!e.contains("promotions")||!e["promotions"].is_object()) continue;
        auto& promos=e["promotions"];
        string key=teaser?"upcomingPromotionalOffers":"promotionalOffers";
        if(!promos.contains(key)) continue;
        for(auto& group:promos[key]) for(auto& offer:group.at("promotionalOffers")) try {
            auto& d=offer.at("discountSetting");
            if(field(d,"discountType")!="PERCENTAGE"||d.at("discountPercentage")!=0) continue;
            string start=field(offer,"startDate"),end=field(offer,"endDate");
            time_t a,b;
            try{a=timestamp(start);b=timestamp(end);}catch(const runtime_error&){++invalid;continue;}
            if(b<=now||a>=b) continue;
            if(teaser) {
                if(a>now&&(!next||a<next)) next=a;
                sql("INSERT OR IGNORE INTO mystery_slots VALUES(?,?,?,?)",{region,start,end,field(e,"id")});
            } else if(a<=now&&seen.insert(slug).second) {
                bool mystery=vaulted||!sql("SELECT 1 FROM mystery_slots WHERE country=? AND offer_id=? AND offer_id<>'' AND CAST(strftime('%s',starts_at) AS INTEGER)=?",{region,field(e,"id"),to_string(a)}).empty();
                games.push_back({{"title",title},{"slug",slug},{"start",a},{"end",b},{"mystery",mystery},
                    {"path",string(kind=="BUNDLE"?"/bundles/":"/p/")+slug}});
                auto& g=games.back();
                auto& price=e.at("/price/totalPrice"_json_pointer);
                if(price.contains("originalPrice")&&price["originalPrice"].is_number_integer()&&price["originalPrice"]>0){
                    g["amount"]=price["originalPrice"];
                    g["currency"]=field(price,"currencyCode");
                    if(price.contains("/currencyInfo/decimals"_json_pointer))
                        g["digits"]=price.at("/currencyInfo/decimals"_json_pointer);
                }
                if(e.contains("keyImages")&&e["keyImages"].is_array())for(auto& image:e["keyImages"]){
                    auto url=field(image,"url");
                    if(url.starts_with("https://cdn1.epicgames.com/")||url.starts_with("https://cdn2.unrealengine.com/")){
                        g["art"]=url;
                        if(field(image,"type")=="OfferImageWide")break;
                    }
                }
                if(addon){
                    g["addon"]=true;
                    g["base"]=e.contains("mainGame")?product(e["mainGame"]):"";
                }
            }
        }catch(const Json::exception&){++invalid;}
    }catch(const Json::exception&){++invalid;}
    // A teaser can disappear before the replacement game reaches the catalog.
    // Keep its scheduled time across refreshes and restarts.
    auto slots=sql("SELECT CAST(strftime('%s',starts_at) AS INTEGER) AS t FROM mystery_slots WHERE country=? AND t BETWEEN ?+0 AND ?+0 ORDER BY t DESC",
        {region,to_string(now-179),to_string(now+60)});
    bool awaiting=false;
    for(const auto& row:slots){
        auto slot=stoll(row[0]);
        if(slot>now){
            if(!next||slot<next)next=slot;
            continue;
        }
        awaiting=none_of(games.begin(),games.end(),[&](const Json& g){
            return g.at("start").get<time_t>()>=slot;
        });
        break;
    }
    return {{"games",games},{"next",next},{"invalid",invalid},{"awaiting",awaiting}};
}
time_t catalogDeadline(const Json& data,time_t now){
    auto due=now+(data.at("awaiting").get<bool>()?5:60);
    auto next=data.at("next").get<time_t>();
    if(next>now)due=min(due,next);
    for(auto& g:data.at("games"))due=min(due,g.at("end").get<time_t>());
    return due;
}
