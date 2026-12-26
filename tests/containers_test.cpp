// The containers list (src/containers.h) and the download rows that remember theirs.
#include "../src/containers.h"
#include "../src/downloads.h"
#include <cassert>
#include <sstream>
int main(){
    using namespace Containers;
    List l;const int a=l.Add("Perso \"1\"",2),b=l.Add("",5);assert(a==1&&b==2&&l.next==3);
    l.items[1].wipe=true;List r=Parse(Text(l));
    assert(r.next==3&&r.items.size()==2&&r.items[0].name==l.items[0].name&&r.items[1].wipe&&r.items[1].colour==5);
    r.items.erase(r.items.begin());
    assert(r.Restore(1)==0);                                  // deleted: its pages open nowhere else
    assert(r.Restore(2)==2&&r.Restore(7)==7&&r.next==8);      // never issued here (lost file): listed again
    assert(r.Add("",0)==8);                                   // ids never reused
    assert(Parse("garbage").items.empty()&&ProfileName(4)==L"fae-c4");
    namespace DL=NativeChrome::Downloads;
    DL::Item item;item.id=1;item.path=L"C:\\x\\a.zip";item.uri=L"https://a.test/a.zip";item.state=DL::State::Failed;item.container=3;
    std::stringstream s;DL::WriteHistory(s,{item});int next=1;auto back=DL::ReadHistory(s,next);
    assert(back.size()==1&&back[0].container==3&&back[0].kept.empty());
}
