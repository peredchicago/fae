#pragma once
// « Mode Plume », lever 4: the ad blocker (uBlock Origin Lite, unmodified) with more of its OWN lists, all network
// (declarativeNetRequest) lists: fewer third-party scripts and frames load, so less memory. Its filtering mode is left
// as it is: « complete » would add content scripts to every page (more memory) and asks for site permissions.
// uBOL takes its settings only from its own pages: its dashboard, opened hidden (src/extension-page.h), sends it the
// messages its options page sends (getEnabledRulesets, applyRulesets). Done once per change:
// <dataDir>\adblock-plume remembers « <extension id>\n<1|0> » of the last change made.
// Turning Plume off (or the blocker off) removes exactly these lists again.
const wchar_t* const PlumeLists[]={L"adguard-spyware-url",L"annoyances-social",L"annoyances-widgets",L"annoyances-others",L"annoyances-notifications",L"fra-0"};
bool plumeAdBlockBusy=false,plumeAdBlockAgain=false;
std::wstring PlumeAdBlockFile(){return dataDir+L"\\adblock-plume";}
std::string PlumeAdBlockApplied(){std::string text;std::ifstream in(std::filesystem::path(PlumeAdBlockFile()),std::ios::binary);text.assign(std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>());return text;}
void PlumeAdBlock(){
    if(smoke||privateWindow||halted||!environment.p||!window||WorkspaceParked())return;
    if(plumeAdBlockBusy){plumeAdBlockAgain=true;return;}
    const auto id=AdBlockId(0);if(id.empty()||!AdBlockWanted(0))return;   // not installed (yet), or not the blocker at work: its pages do not open
    const bool want=settings.plume;const std::string marker=Utf8(id)+"\n"+(want?"1":"0");
    const std::string applied=PlumeAdBlockApplied();
    if(applied==marker||(applied.empty()&&!want))return;   // already so (never changed: nothing to take back)
    std::wstring lists;for(auto* l:PlumeLists)lists+=(lists.empty()?L"'":L",'")+std::wstring(l)+L"'";
    const std::wstring script=L"(async()=>{const add=["+lists+L"],on="+(want?L"true":L"false")+L";"
        L"const cur=await chrome.runtime.sendMessage({what:'getEnabledRulesets'})||[];const next=new Set(cur);for(const l of add){if(on)next.add(l);else next.delete(l)}"
        L"await chrome.runtime.sendMessage({what:'applyRulesets',enabledRulesets:[...next]});"
        L"const after=await chrome.runtime.sendMessage({what:'getEnabledRulesets'})||[];return add.every(l=>after.includes(l)===on)?'fae-ok':'fae-no'})()";
    plumeAdBlockBusy=true;
    RunInExtension(L"chrome-extension://"+id+L"/dashboard.html",script,[marker](const std::wstring& json){
        const bool ok=ExtensionPageOk(json);plumeAdBlockBusy=false;
        if(ok){std::ofstream out(std::filesystem::path(PlumeAdBlockFile()),std::ios::binary|std::ios::trunc);out<<marker;}
        Log(std::wstring(L"PLUME ad blocker lists: ")+(!ok?L"not changed":marker.back()=='1'?L"added":L"removed"));
        if(plumeAdBlockAgain){plumeAdBlockAgain=false;Defer([]{PlumeAdBlock();});}});
}
