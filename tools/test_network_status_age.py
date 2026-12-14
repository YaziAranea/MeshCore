"""Exercise actual SmartUI network status retention with independent RTC and millis."""
from pathlib import Path
from test_ui_sessions_v006 import function, run_cpp

ROOT = Path(__file__).resolve().parents[1]


def run(out):
    header = (ROOT / "examples/companion_radio/MyMesh.h").read_text(encoding="utf-8")
    source = (ROOT / "examples/companion_radio/MyMesh.cpp").read_text(encoding="utf-8")
    ui = (ROOT / "src/helpers/ui/companion-new/UITask.cpp").read_text(encoding="utf-8")
    network_screen = ui.split("} else if (_page == HomePage::NETWORK) {", 1)[1].split(
        "#if UI_V4_3_OLED_PROFILE", 1)[0]
    getter = header.split("  int  getRecentNetworkStatus(", 1)[1].split(";", 1)[0]
    definitions = header[header.index("#ifndef NETWORK_STATUS_TABLE_SIZE"):
                         header.index("#ifndef RECENT_CHAT_TABLE_SIZE")]
    assert "networkStatusSeconds();" in function(source, "void MyMesh::loop()")
    methods = "\n".join(function(source, marker) for marker in (
        "uint32_t MyMesh::networkStatusSeconds(", "void MyMesh::noteNetworkSample(",
        "void MyMesh::logRxRaw(", "void MyMesh::noteNetworkStatus(", "static uint32_t hashTrafficName(",
        "void MyMesh::noteTrafficStatus(", "int MyMesh::getRecentNetworkStatus("))
    code = r'''
#include <cassert>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <cstdlib>
''' + definitions + r'''
enum { ADV_TYPE_NONE, ADV_TYPE_CHAT, ADV_TYPE_REPEATER };
struct ContactInfo { struct {uint8_t pub_key[32]={};} id; char name[32]={}; uint8_t type=ADV_TYPE_CHAT; };
struct StrHelper {static void strzcpy(char* out,const char* in,size_t n) {snprintf(out,n,"%s",in);} };
uint32_t tick=0;
uint32_t millis(){return tick;}
enum { MAX_FRAME_SIZE=16, PUSH_CODE_LOG_RX_DATA=1 };
struct MyMesh {
  NetworkStatusEntry network_status[NETWORK_STATUS_TABLE_SIZE]={};
  struct Serial {bool isConnected(){return false;} void writeFrame(const uint8_t*,int){assert(false);}} serial;
  Serial* _serial=&serial; uint8_t out_frame[MAX_FRAME_SIZE];
  struct Clock {uint32_t now=1800000000; uint32_t getCurrentTime(){return now;}} rtc;
  Clock* getRTCClock(){return &rtc;}
  int8_t last_rx_snr_q4=0,last_rx_rssi=0;
  bool have_rx_sample=false;
  uint32_t network_clock_s=0,network_clock_ms=0;
  uint32_t networkStatusSeconds();
  uint8_t getRouteStatusFlags(uint8_t){return NETWORK_STATUS_DIRECT;}
  void noteNetworkSample(const uint8_t*,const char*,uint8_t,uint8_t,uint8_t);
  void logRxRaw(float,float,const uint8_t*,int);
  void noteNetworkStatus(const ContactInfo&,uint8_t);
  void noteTrafficStatus(const char*,uint8_t,uint8_t,uint8_t);
  int getRecentNetworkStatus(''' + getter + r''';
};
''' + methods + r'''
int readScreen(MyMesh& the_mesh,NetworkStatusEntry* network_status){
  const int UI_RECENT_LIST_SIZE=4;
''' + network_screen + r'''
  return count;
}
int main(){
  MyMesh m;NetworkStatusEntry rows[NETWORK_STATUS_TABLE_SIZE];ContactInfo a,b;
  a.id.pub_key[0]=1;b.id.pub_key[0]=2;strcpy(a.name,"A");strcpy(b.name,"B");
  tick=1000;m.logRxRaw(3,-70,nullptr,0);m.noteNetworkStatus(a,1);
  assert(m.getRecentNetworkStatus(rows,4)==1);
  tick+=900000;m.rtc.now+=900;assert(m.getRecentNetworkStatus(rows,4)==1);
  tick+=1000;m.rtc.now++;assert(m.getRecentNetworkStatus(rows,4)==0);
  tick+=59000;m.rtc.now+=59-3600; // Backward correction at 16 minutes.
  assert(m.getRecentNetworkStatus(rows,4)==0);
  m.noteNetworkStatus(b,1);m.rtc.now+=7200;
  assert(m.getRecentNetworkStatus(rows,4)==1 && !strcmp(rows[0].name,"B"));
  assert(m.getRecentNetworkStatus(rows,16,UINT32_MAX)==2 && !strcmp(rows[1].name,"A"));
  m.noteNetworkStatus(a,1);m.noteNetworkStatus(b,1);m.noteNetworkStatus(a,1);
  assert(m.getRecentNetworkStatus(rows,16)==2 && !strcmp(rows[0].name,"A"));
  // Zero is valid for both an RX sample and a subsecond uptime.
  MyMesh fresh;tick=0;fresh.rtc.now=0;fresh.logRxRaw(3,-70,nullptr,0);
  fresh.noteNetworkStatus(a,1);assert(fresh.getRecentNetworkStatus(rows,4)==1);
  // A full millis cycle with no display refresh must not resurrect old rows.
  tick=0x80000000U;fresh.networkStatusSeconds();
  tick=0xfffffff0U;fresh.networkStatusSeconds();fresh.noteNetworkStatus(b,1);
  tick=0x10U;fresh.networkStatusSeconds();
  assert(fresh.getRecentNetworkStatus(rows,4)==1 && !strcmp(rows[0].name,"B"));
  assert(fresh.getRecentNetworkStatus(rows,16,UINT32_MAX)==2);
  tick+=901000U;assert(fresh.getRecentNetworkStatus(rows,4)==0);
  MyMesh entries;tick=100;entries.logRxRaw(3,-70,nullptr,0);
  for(int i=0;i<20;++i){a.id.pub_key[0]=i+1;entries.noteNetworkStatus(a,1);}
  assert(entries.getRecentNetworkStatus(rows,16,UINT32_MAX)==16);
  for(int i=0;i<16;++i)assert(rows[i].pubkey_prefix[0]==20-i);
  puts("PASS network age 900/901s, RTC jumps, same-second order, wrap, unfiltered history and eviction");
  MyMesh mixed;tick=1000;mixed.logRxRaw(3,-70,nullptr,0);
  mixed.noteNetworkStatus(b,0);
  for(int i=0;i<4;++i){
    tick+=1000;char name[]="Chat 1";name[5]+=i;
    mixed.noteTrafficStatus(name,i,0,NETWORK_STATUS_CHANNEL_TRAFFIC);
  }
  assert(readScreen(mixed,rows)==1 && !strcmp(rows[0].name,"B"));
  assert(mixed.getRecentNetworkStatus(rows,16,UINT32_MAX)==5);
  assert(!strcmp(rows[0].name,"Chat 4") && !strcmp(rows[4].name,"B"));
  for(int i=0;i<5;++i){a.id.pub_key[0]=i+10;mixed.noteNetworkStatus(a,0);}
  assert(readScreen(mixed,rows)==4);
  for(int i=0;i<4;++i)assert(rows[i].pubkey_prefix[0]==14-i);
  tick+=901000U;assert(readScreen(mixed,rows)==0);
  assert(mixed.getRecentNetworkStatus(rows,16,UINT32_MAX)==10);
  puts("PASS actual Network screen selects fresh nodes before limiting rows; complete mention history retained");
}
'''
    print(run_cpp(code, out, "network_status"), end="")


if __name__ == "__main__":
    run(ROOT / "qa_outputs/network-status")
