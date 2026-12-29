#pragma once
#include <commdlg.h>
#pragma comment(lib,"comdlg32.lib")
constexpr UINT requestUpgrade=WM_APP+65;
string notice;
time_t nextUpdate=time(nullptr)+90;
filesystem::path appFolder(){
    wchar_t exe[MAX_PATH]{};
    GetModuleFileNameW(nullptr,exe,MAX_PATH);
    return filesystem::path(exe).parent_path();
}
void launchManager(bool rollback,bool recover=false){
    auto file=appFolder()/L"Update.exe";
    if(!filesystem::exists(file)){notice="Install the release package to enable updates.";return;}
    auto args=recover?L"--recover":rollback?L"--rollback":L"--check";
    if(INT_PTR(ShellExecuteW(nullptr,L"open",file.c_str(),args,nullptr,SW_HIDE))<=32)
        notice="Windows could not start the update manager.";
    else notice=rollback?"Checking rollback availability…":"Checking stable releases…";
    nextUpdate=time(nullptr)+12*3600;
}
string updateStatus(){
    ifstream file(appFolder()/L"update-status.txt");
    string line;
    getline(file,line);
    return line;
}
string csvCell(string v){
    auto i=v.find_first_not_of(" \t\r\n");
    if(i!=string::npos&&string("=+-@").find(v[i])!=string::npos)v.insert(0,"'");
    string s="\"";
    for(auto c:v){if(c=='"')s+='"';s+=c;}
    return s+'"';
}
void writeCsv(ostream& out){
    out<<"\xEF\xBB\xBFProfile,Title,Slug,Outcome,Timestamp UTC,Amount (minor units),Currency,Decimal places,Mystery\r\n";
    auto rows=sql("SELECT c.account,d.title,c.slug,coalesce(o.source,'legacy'),datetime(o.stamp,'unixepoch'),o.game,d.mystery FROM claims c LEFT JOIN claim_details d USING(account,slug) LEFT JOIN ownership_v2 o ON o.profile=c.account AND o.slug=c.slug UNION ALL SELECT profile,'',slug,state,datetime(updated,'unixepoch'),game,'' FROM jobs_v2");
    for(auto& r:rows){
        auto g=r[5].empty()?Json::object():Json::parse(r[5]);
        if(r[1].empty())r[1]=field(g,"title");
        Row columns={r[0],r[1],r[2],r[3],r[4],g.contains("amount")?g["amount"].dump():"",
            field(g,"currency"),g.contains("digits")?g["digits"].dump():"",r[6]};
        for(size_t i=0;i<columns.size();++i)out<<(i?",":"")<<csvCell(columns[i]);
        out<<"\r\n";
    }
}
void exportCsv(HWND owner){
    wchar_t file[MAX_PATH]=L"Epic-collection.csv";
    OPENFILENAMEW dlg{sizeof(dlg)};
    dlg.hwndOwner=owner;dlg.lpstrFilter=L"CSV files\0*.csv\0";
    dlg.lpstrFile=file;dlg.nMaxFile=MAX_PATH;dlg.lpstrDefExt=L"csv";
    dlg.Flags=OFN_OVERWRITEPROMPT|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST;
    if(!GetSaveFileNameW(&dlg))return;
    ofstream out(filesystem::path(file),ios::binary);
    writeCsv(out);
    out.close();
    notice=out?"Export complete.":"Could not write the CSV.";
}
