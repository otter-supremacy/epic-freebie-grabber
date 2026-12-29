using System;
using System.IO;
using System.Diagnostics;
using System.Net;
using System.Text;
using System.Threading;
using System.Security.Cryptography;
using System.Runtime.InteropServices;
using System.Reflection;

internal static class Updater {
    const string Repo = "https://github.com/otter-supremacy/epic-freebie-grabber/releases/latest/download/";
    const string App = "EpicWatcher.exe";
    const string Backup = "previous.exe";
    const string Candidate = "candidate.exe";
    const string Pending = "upgrade.pending";
    const string Ready = "upgrade.ready";
    const string VersionPath = "version.txt";
    const string Blocked = "blocked-version.txt";
    static readonly string Db = Path.Combine(Environment.GetEnvironmentVariable("USERPROFILE"),".epic-free-games.sqlite3");

    [DllImport("user32.dll", CharSet=CharSet.Unicode)]
    static extern IntPtr FindWindow(string cls,string title);
    [DllImport("user32.dll")]
    static extern IntPtr SendMessageTimeout(IntPtr window,uint message,IntPtr w,IntPtr l,uint flags,uint timeout,out IntPtr result);

    static string Hash(string path){
        using(var s=File.OpenRead(path))
        using(var sha=SHA256.Create())return BitConverter.ToString(sha.ComputeHash(s)).Replace("-","");
    }
    static void Verify(string payload,string signature){
        using(var rsa=new RSACryptoServiceProvider())
        using(var reader=new StreamReader(Assembly.GetExecutingAssembly().GetManifestResourceStream("publisher.xml"))){
            rsa.PersistKeyInCsp=false;
            rsa.FromXmlString(reader.ReadToEnd());
            if(!rsa.VerifyData(Encoding.UTF8.GetBytes(payload),"SHA256",Convert.FromBase64String(signature)))
                throw new InvalidDataException("Untrusted release");
        }
    }
    static string Read(string path,string fallback){
        return File.Exists(path)?File.ReadAllText(path).Trim():fallback;
    }
    static void Status(string text){File.WriteAllText("update-status.txt",text,Encoding.ASCII);}
    static Process Start(string file,string args){
        return Process.Start(new ProcessStartInfo(Path.GetFullPath(file),args){UseShellExecute=false,CreateNoWindow=true});
    }
    static bool Test(string path,string mode){
        using(var p=Start(path,mode))return p.WaitForExit(30000)&&p.ExitCode==0;
    }
    static bool StopIdle(){
        var window=FindWindow("EpicWatcherNative","Epic Freebie Grabber");
        IntPtr result;
        if(window==IntPtr.Zero||SendMessageTimeout(window,0x8041,IntPtr.Zero,IntPtr.Zero,2,4000,out result)==IntPtr.Zero||result==IntPtr.Zero)return false;
        return WaitForExit();
    }
    static bool WaitForExit(){
        for(int i=0;i<100;i++){
            bool running=false;
            foreach(var p in Process.GetProcessesByName("EpicWatcher")){
                try{if(String.Equals(p.MainModule.FileName,Path.GetFullPath(App),StringComparison.OrdinalIgnoreCase))running=true;}
                catch(InvalidOperationException){}
                finally{p.Dispose();}
            }
            if(!running)return true;
            Thread.Sleep(150);
        }
        return false;
    }
    static bool Download(string current,out string next){
        next=null;
        ServicePointManager.SecurityProtocol=SecurityProtocolType.Tls12;
        using(var client=new WebClient()){
            client.Headers["User-Agent"]="EpicFreebieGrabber-Updater";
            string[] lines=Encoding.UTF8.GetString(client.DownloadData(Repo+"release.txt")).Trim().Replace("\r","").Split('\n');
            if(lines.Length!=3)throw new InvalidDataException();
            Verify(lines[0]+"\n"+lines[1],lines[2]);
            next=lines[0];
            if(new Version(next)<=new Version(current)){Status("Latest stable version installed.");return false;}
            if(next==Read(Blocked,"")){Status("Waiting for a release newer than the rolled-back version.");return false;}
            client.DownloadFile(Repo+App,Candidate);
            if(Hash(Candidate)!=lines[1])throw new InvalidDataException();
            return true;
        }
    }
    static void Recover(){
        if(!File.Exists(Pending))return;
        string[] journal=File.ReadAllLines(Pending);
        if(journal.Length<3)throw new InvalidDataException();
        if(!WaitForExit())throw new IOException();
        if(Hash(App)!=journal[2]){
            if(Hash(Backup)!=journal[2])throw new InvalidDataException();
            File.Replace(Backup,App,null);
            if(File.Exists("before.sqlite3"))File.Copy("before.sqlite3",Db,true);
        }
        File.WriteAllText(VersionPath,journal[0]);
        File.WriteAllText(Blocked,journal[1]);
        File.Delete(Pending);
        Status("Update failed. Restored the previous release.");
    }
    static int Run(string mode){
#if TEST_RECOVERY
        if(mode!="--simulate")return 1;
        Recover();
        return 0;
#else
        if(mode=="--verify"){
            var lines=File.ReadAllLines("release.txt");
            Verify(lines[0]+"\n"+lines[1],lines[2]);
            return Hash(App)==lines[1]?0:1;
        }
        if(File.Exists(Pending)){Recover();Start(App,"--background");return 0;}
        if(mode=="--recover")return 0;
        var current=Read(VersionPath,"2.0.0");
        string next;
        if(mode=="--rollback"){
            next=Read("previous.version","1.0.0");
            if(!File.Exists(Backup)||Hash(Backup)!=Read("previous.sha256",""))throw new InvalidDataException();
            File.Copy(Backup,Candidate,true);
        }else if(!Download(current,out next))return 0;
        if(!Test(Candidate,"--self-test"))throw new InvalidDataException();
        if(!StopIdle()){Status("Update deferred while the watcher is busy.");return 0;}
        try{
            if(File.Exists(Db+"-wal")||File.Exists(Db+"-journal"))throw new IOException();
            if(File.Exists(Db))File.Copy(Db,"before.sqlite3",true);
            File.Delete(Ready);
            var hash=Hash(App);
            File.WriteAllLines("upgrade.tmp",new[]{current,next,hash});
            File.Move("upgrade.tmp",Pending);
            File.Replace(Candidate,App,Backup);
            File.WriteAllText("previous.version",current);
            File.WriteAllText("previous.sha256",hash);
            bool legacy=new Version(next).Major<2;
            if(!legacy&&!Test(App,"--probe"))throw new InvalidDataException();
            if(!legacy){
                using(var p=Start(App,"--candidate")){
                    for(int i=0;i<120&&!File.Exists(Ready)&&!p.HasExited;i++)Thread.Sleep(250);
                    if(!File.Exists(Ready)){
                        Test(App,"--exit");
                        throw new IOException();
                    }
                }
            }
            File.WriteAllText(VersionPath,next);
            if(mode=="--rollback")File.WriteAllText(Blocked,current);
            File.Delete(Pending);
            if(legacy)Start(App,"--background");
            Status("Installed "+next+".");
            return 0;
        }catch{
            Recover();
            Start(App,"--background");
            return 2;
        }
#endif
    }
    static int Main(string[] args){
        Directory.SetCurrentDirectory(AppDomain.CurrentDomain.BaseDirectory);
        bool acquired;
        using(var guard=new Mutex(true,@"Local\EpicFreebieUpdateV2",out acquired)){
            if(!acquired)return 0;
            try{return Run(args.Length==0?"":args[0]);}
            catch(WebException){Status("Release feed unavailable. Will retry later.");return 1;}
            catch(Exception ex){Status("Update stopped safely. "+ex.GetType().Name);return 1;}
        }
    }
}
