// Prüft die WLAN-Auswahl am Rechner mit einer nachgebildeten Funkumgebung
#include <cstdio>
#include <vector>
#include "../src/wifi_join.h"
struct Ap { int net, rssi, ch; bool works, hidden; };
static std::vector<Ap> air; static uint32_t now_; static uint32_t scanEnd, joinAt; static int scanRes, scans, joins; static bool up; static int cur=-1; static bool reject;
static WifiJoin w; static int bad,n;
static void ok(const char*t,bool c){n++;if(!c){bad++;printf("FEHL %s\n",t);}}
static void reset(std::vector<Ap> a,bool h1=true,bool h2=true){air=a;w=WifiJoin();now_=0;scanRes=0;scans=joins=0;up=false;cur=-1;reject=false;w.have[0]=h1;w.have[1]=h2;
 w.startScan=[]{scans++;scanEnd=now_+2000;cur=-1;};
 w.scanCount=[]()->int{return scanRes<0?scanRes:((int32_t)(now_-scanEnd)<0?-1:(int)air.size());};
 w.endScan=[]{};
 w.scanCell=[](int i,WifiCell&c){auto&a=air[i];if(a.net<0||a.hidden)return false;memset(&c,0,sizeof c);c.bssid[5]=i;c.channel=a.ch;c.rssi=a.rssi;c.net=a.net;return true;};
 w.join=[](const WifiCell&c){joins++;joinAt=now_;cur=-1;if(c.channel)cur=c.bssid[5];else for(size_t i=0;i<air.size();i++)if(air[i].hidden&&air[i].net==c.net)cur=i;};
 w.failed=[]{return reject;};}
static uint32_t run(uint32_t ms){for(uint32_t k=0;k<ms;k+=5,now_+=5){up=cur>=0&&air[cur].works&&w.state!=WifiJoin::SCAN&&now_-joinAt>1500;if(up){w.connected(now_);return now_;}w.tick(now_,5000);}return 0;}
int main(){
 reset({{0,-70,1,true,false},{0,-50,6,true,false},{1,-60,11,true,false}});uint32_t t=run(30000);ok("stärkster zuerst",cur==1);ok("unter 5 s verbunden",t&&t<5000);
 std::vector<Ap> many;for(int i=0;i<40;i++)many.push_back({i%3-1,-90+i,1+i%11,true,false});reset(many);ok("40 Zugangspunkte",run(30000)&&air[cur].rssi==-52);ok("höchstens 8 gemerkt",w.cnt<=8);
 reset({{0,-50,1,false,false},{0,-60,1,false,false},{1,-80,6,true,false}});t=run(60000);ok("weicht aus",t&&cur==2&&joins==3);
 reset({{0,-50,1,false,false},{1,-80,6,true,false}});reject=true;t=run(60000);ok("Ablehnung geht schneller weiter",cur==1||t);
 reset({{0,-50,1,true,true}},true,false);ok("verstecktes Netz",run(30000));
 many.clear();for(int i=0;i<12;i++)many.push_back({0,-60,1,false,false});many.push_back({1,-60,1,true,true});reset(many);ok("verstecktes Netz neben vielen",run(200000)&&air[cur].hidden);
 reset({});ok("nichts da",!run(60000));ok("sucht weiter",scans>=2);
 reset({},false,false);run(20000);ok("ohne Netz keine Suche",scans==0);
 reset({{0,-50,1,true,false}});scanRes=-2;ok("Suche schlägt fehl",!run(20000));scanRes=0;ok("erholt sich",run(60000));
 reset({{0,-50,1,true,false}});scanRes=-1;run(11000);ok("Suche hängt: bricht ab",w.state!=WifiJoin::SCAN);
 reset({{0,-50,1,true,false}});run(30000);int s=scans;uint32_t a=now_;cur=-1;while(now_<a+4900){w.tick(now_,5000);now_+=5;}ok("nach Abriss 5 s Ruhe",scans==s);ok("dann neu verbunden",run(30000));
 reset({{0,-50,1,true,false}});now_=0xFFFFF000;w.since=now_;ok("Überlauf der Uhr",run(30000)||up);
 printf("%d WLAN-Prüfungen, %d Fehler\n",n,bad);return bad>0;}
