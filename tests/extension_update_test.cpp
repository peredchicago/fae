// Updates of the store's extensions as files (src/extension-update.h): versions, the service's answer, added rights,
// staging, putting in place, a cut in the middle, a version the engine never confirms.
// Build: g++ -std=c++17 -static tests/extension_update_test.cpp -lbcrypt -o build/extension_update_test.exe
#include "../src/extension-update.h"
#include <cstdio>
using namespace ExtensionUpdate;
static int failures=0;
static void Check(bool ok,const char* what){if(!ok){++failures;std::printf("FAIL: %s\n",what);}else std::printf("ok   %s\n",what);}
static void Write(const std::wstring& p,const std::string& s){std::ofstream o(std::filesystem::path(p),std::ios::binary);o<<s;}
static void Folder(const std::wstring& f,const std::string& version){CreateDirectoryW(f.c_str(),nullptr);Write(f+L"\\manifest.json","{\"name\":\"x\",\"version\":\""+version+"\"}");}
static Rights Of(const std::string& json){EP::Manifest m;EP::ParseJsonc(json,m.json);return RightsOf(m);}
static void Put16(std::string& s,unsigned v){s+=char(v&255);s+=char((v>>8)&255);}
static void Put32(std::string& s,std::uint32_t v){for(int i=0;i<4;++i)s+=char((v>>(8*i))&255);}
// A CRX2 with one stored manifest: the id is its key's.
static std::string Package(const std::string& key,const std::string& body){
    const std::string name="manifest.json";std::string z,d;const auto crc=Deflate::Crc32(body.data(),body.size());
    Put32(z,0x04034b50);Put16(z,20);for(int i=0;i<4;++i)Put16(z,0);Put32(z,crc);Put32(z,(std::uint32_t)body.size());Put32(z,(std::uint32_t)body.size());Put16(z,(unsigned)name.size());Put16(z,0);z+=name+body;
    Put32(d,0x02014b50);Put16(d,20);Put16(d,20);for(int i=0;i<4;++i)Put16(d,0);Put32(d,crc);Put32(d,(std::uint32_t)body.size());Put32(d,(std::uint32_t)body.size());Put16(d,(unsigned)name.size());for(int i=0;i<4;++i)Put16(d,0);Put32(d,0);Put32(d,0);d+=name;
    const auto at=(std::uint32_t)z.size();z+=d;Put32(z,0x06054b50);Put16(z,0);Put16(z,0);Put16(z,1);Put16(z,1);Put32(z,(std::uint32_t)d.size());Put32(z,at);Put16(z,0);
    std::string c="Cr24";Put32(c,2);Put32(c,(std::uint32_t)key.size());Put32(c,3);return c+key+"sig"+z;
}
int main(){
    Check(Newer("1.10","1.9")&&!Newer("1.9","1.10"),"versions: number by number, not letter by letter");
    Check(!Newer("1.0","1.0.0.0")&&Newer("1.0.0.1","1")&&Newer("2026.1218.1630","2026.1218.163"),"versions: a missing number is 0");
    Check(!Newer("2.0-beta","1")&&!Newer("","1")&&!Newer("2","")&&!Newer("1.2.3.4.5","1")&&!Newer("99999999999","1"),"versions: unreadable is never newer");
    const std::string id(32,'a'),other(32,'b');const std::wstring wid(32,L'a');
    const std::string xml="<?xml version=\"1.0\"?><gupdate protocol=\"2.0\"><daystart elapsed_days=\"1\"/><app appid=\""+other+"\" status=\"error-unknownApplication\"/><app appid=\""+id+"\" cohort=\"1::\" status=\"ok\"><updatecheck codebase=\"https://x/a_9_9.crx\" size=\"1\" status=\"ok\" version=\"2.1.0\"/></app></gupdate>";
    Check(OfferedVersion(xml,id)=="2.1.0","answer: the version offered");
    Check(OfferedVersion(xml,other).empty(),"answer: unknown to the store (the next one's version is not taken)");
    Check(OfferedVersion("<gupdate><app appid=\""+id+"\" status=\"ok\"><updatecheck status=\"noupdate\"/></app></gupdate>",id).empty(),"answer: nothing new");
    Check(!IsReply("<html>Wi-Fi</html>")&&IsReply(xml),"answer: a captive page is not one");
    std::vector<Installed> many(45,Installed{wid,L"","1.2.3"});const auto url=CheckUrl(Service,L"159.0.1.2",many,40);
    Check(url.find(L"response=updatecheck")!=url.npos&&url.find(L"%26v%3D1.2.3%26uc")!=url.npos&&CheckUrl(Service,L"159.0.1.2",many,0).size()<2048,"request: version sent, address short enough");
    Check(PackageUrl(L"http://127.0.0.1:1/crx",wid,L"159.0")==L"http://127.0.0.1:1/crx?response=redirect&prodversion=159.0&acceptformat=crx2,crx3&x=id%3D"+wid+L"%26uc","request: the package's address on a test service");
    const auto now=Of(R"({"permissions":["storage","https://a.test/*"],"content_scripts":[{"matches":["https://b.test/*"]}]})");
    auto add=[&](const char* next){return Added(now,Of(next));};
    Check(add(R"({"permissions":["storage"],"host_permissions":["https://a.test/*","https://b.test/*"]})").sites.empty(),"rights: the same sites moved elsewhere: nothing added");
    Check(add(R"({"permissions":["storage","tabs"]})").names==std::vector<std::string>{"tabs"},"rights: a new API");
    Check(add(R"({"host_permissions":["<all_urls>"]})").sites.size()==1&&add(R"({"content_scripts":[{"matches":["https://c.test/*"]}]})").sites.size()==1,"rights: new sites, hosts or content scripts");
    Check(Added(Of(R"({"host_permissions":["<all_urls>"]})"),Of(R"({"host_permissions":["https://c.test/*","<all_urls>"]})")).sites.empty(),"rights: every site already had");
    Check(Added(Of(R"({"host_permissions":["*://*/*"]})"),Of(R"({"host_permissions":["file:///*"]})")).sites.size()==1&&Added(Of(R"({"host_permissions":["*://*/*"]})"),Of(R"({"host_permissions":["<all_urls>"]})")).sites.size()==1,"rights: files are not web sites");
    Check(add(R"({"permissions":[{"usbDevices":[]}]})").names==std::vector<std::string>{"usbDevices"},"rights: an object counts by its name");

    wchar_t tmp[MAX_PATH];GetTempPathW(MAX_PATH,tmp);const std::wstring root=std::wstring(tmp)+L"fae-extension-update-test";Erase(root);CreateDirectoryW(root.c_str(),nullptr);
    State s;s.checked=1000;s.refused[id]="3.0";s.failed[id]="2.9";s.tried[id]=2;Check(WriteState(root,s),"state: written");
    auto back=ReadState(root);Check(back.checked==1000&&back.refused[id]=="3.0"&&back.failed[id]=="2.9"&&back.tried[id]==2,"state: read back");
    Check(!Due(back,1000+Day-1)&&Due(back,1000+Day)&&Due(back,5)&&Due(State{},5),"state: once a day, a clock set back included");Erase(StateFile(root));

    const std::string key="une cle";const std::wstring real=EP::Widen(EP::IdFromKey(key));const std::wstring F=root+L"\\"+real+L"-1.0";std::string error;
    Folder(F,"1.0");const Installed had{real,F,"1.0"};
    Check(Stage(root,had,Package("autre cle","{\"name\":\"x\",\"version\":\"2.0\"}"),error)==Fetched::Bad&&error=="wrong_id"&&!Exists(Next(root,real)),"stage: another id is refused");
    Check(Stage(root,had,Package(key,"{\"name\":\"x\",\"version\":\"1.0\"}"),error)==Fetched::NotNewer&&!Exists(Next(root,real)),"stage: the same version leaves nothing");
    Check(Stage(root,had,Package(key,"{\"name\":\"x\",\"version\":\"2.0\"}").substr(0,60),error)==Fetched::Bad&&!Exists(Fetch(root,real)),"stage: a cut download leaves nothing");
    Check(Stage(root,had,Package(key,"{\"name\":\"x\",\"version\":\"2.0\",\"permissions\":[\"tabs\"]}"),error)==Fetched::More&&Exists(Ask(root,real))&&!Exists(Next(root,real)),"stage: more rights wait for an answer");
    Check(Stage(root,had,Package(key,"{\"name\":\"x\",\"version\":\"2.0\"}"),error)==Fetched::Ready&&VersionIn(Next(root,real))=="2.0"&&!Exists(Ask(root,real)),"stage: ready");
    State t;Check(Place(root,real,F,t,true)==Placed::Failed&&!Exists(F)&&Exists(Old(root,real)),"cut between the two renames: the folder is away");
    t=ReadState(root);Check(Place(root,real,F,t)==Placed::PutBack&&VersionIn(F)=="1.0"&&Exists(Next(root,real)),"next start: the former version is back, the new one still waits");
    t=ReadState(root);Check(Place(root,real,F,t)==Placed::Done&&VersionIn(F)=="2.0"&&VersionIn(Old(root,real))=="1.0"&&ReadState(root).tried[EP::Narrow(real)]==1,"the start after: placed, the former one kept");
    bool waits=true;for(int i=0;i<Starts-1;++i){t=ReadState(root);waits&=Place(root,real,F,t)==Placed::Nothing&&VersionIn(F)=="2.0";}Check(waits,"not confirmed: kept a few starts");
    t=ReadState(root);Check(Place(root,real,F,t)==Placed::PutBack&&VersionIn(F)=="1.0"&&ReadState(root).failed[EP::Narrow(real)]=="2.0","never confirmed: the former version, and this one no more");
    Stage(root,had,Package(key,"{\"name\":\"x\",\"version\":\"2.1\"}"),error);t=ReadState(root);Place(root,real,F,t);Confirm(real,t);WriteState(root,t);
    t=ReadState(root);Check(Place(root,real,F,t)==Placed::Nothing&&!Exists(Old(root,real))&&VersionIn(F)=="2.1","confirmed: the former content goes, cleaned later if it had to stay");
    Stage(root,Installed{real,F,"2.1"},Package(key,"{\"name\":\"x\",\"version\":\"2.2\"}"),error);HANDLE held=CreateFileW((F+L"\\manifest.json").c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    t=ReadState(root);Check(Place(root,real,F,t)==Placed::Failed&&VersionIn(F)=="2.1"&&!ReadState(root).tried.count(EP::Narrow(real)),"a file held open: nothing moves");CloseHandle(held);
    Check(WaitingId(L".next-"+real)==real&&WaitingId(L"abc").empty()&&WaitingId(L".next-xyz").empty(),"names: the waiting folders are told apart");
    Forget(root,real);Check(!Exists(Next(root,real))&&Exists(F),"forget: only the update goes");Erase(root);
    std::printf("%d failure(s)\n",failures);return failures?1:0;
}
