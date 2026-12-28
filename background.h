#pragma once
#include <shellapi.h>

constexpr auto startupKey=L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr auto startupName=L"EpicFreebieGrabber";
constexpr UINT trayEvent=WM_APP+10, quitWatcher=WM_APP+11, testNotification=WM_APP+12;
const UINT explorerStarted=RegisterWindowMessageW(L"TaskbarCreated");
NOTIFYICONDATAW tray{};
bool trayReady=false;

wstring startupCommand(){
    wchar_t path[MAX_PATH]{};
    auto size=GetModuleFileNameW(nullptr,path,MAX_PATH);
    if(!size||size>=MAX_PATH)return {};
    return L"\""+wstring(path)+L"\" --background";
}
bool startsWithWindows(){
    wchar_t command[512]{};
    DWORD bytes=sizeof(command);
    return RegGetValueW(HKEY_CURRENT_USER,startupKey,startupName,RRF_RT_REG_SZ,
        nullptr,command,&bytes)==ERROR_SUCCESS&&command==startupCommand();
}
bool setStartup(bool enable){
    if(!enable){
        auto result=RegDeleteKeyValueW(HKEY_CURRENT_USER,startupKey,startupName);
        return result==ERROR_SUCCESS||result==ERROR_FILE_NOT_FOUND;
    }
    auto command=startupCommand();
    if(command.empty()||command.size()>=260)return false;
    return RegSetKeyValueW(HKEY_CURRENT_USER,startupKey,startupName,REG_SZ,
        command.c_str(),DWORD((command.size()+1)*sizeof(wchar_t)))==ERROR_SUCCESS;
}
HICON otterIcon(int size){
    return static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(1),
        IMAGE_ICON,size,size,LR_SHARED));
}
void addTray(HWND hwnd){
    tray.cbSize=sizeof(tray);
    tray.hWnd=hwnd;tray.uID=1;tray.uCallbackMessage=trayEvent;
    tray.uFlags=NIF_MESSAGE|NIF_TIP|NIF_ICON;
    tray.hIcon=otterIcon(GetSystemMetrics(SM_CXSMICON));
    wcscpy_s(tray.szTip,L"Epic Freebie Grabber");
    trayReady=Shell_NotifyIconW(NIM_ADD,&tray)!=FALSE;
    if(!trayReady)ShowWindow(hwnd,SW_SHOW);
}
void showDashboard(HWND hwnd){
    ShowWindow(hwnd,SW_RESTORE);
    SetForegroundWindow(hwnd);
}
void trayInput(HWND hwnd,LPARAM event){
    if(event==WM_LBUTTONUP||event==NIN_BALLOONUSERCLICK){showDashboard(hwnd);return;}
    if(event!=WM_RBUTTONUP)return;
    POINT cursor{};
    GetCursorPos(&cursor);
    auto menu=CreatePopupMenu();
    AppendMenuW(menu,MF_STRING,1,L"Open Epic Freebie Grabber");
    AppendMenuW(menu,MF_STRING,2,L"Exit");
    SetForegroundWindow(hwnd);
    auto action=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,cursor.x,cursor.y,0,hwnd,nullptr);
    DestroyMenu(menu);
    PostMessage(hwnd,WM_NULL,0,0);
    if(action==1)showDashboard(hwnd);
    if(action==2)PostMessage(hwnd,quitWatcher,0,0);
}
