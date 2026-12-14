#!/usr/bin/env python3
"""Run production MyMesh local-session boundaries against deterministic stubs."""
from pathlib import Path
import os
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]


def block(source, signature):
    begin = source.index(signature)
    brace = source.index("{", begin)
    depth = 1
    end = brace + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[begin:end]


def function(source, name):
    return block(source, "void MyMesh::" + name + "(")


def main():
    source = (ROOT / "examples/companion_radio/MyMesh.cpp").read_text(encoding="utf-8")
    reset = function(source, "resetLocalAppSession")
    receive = function(source, "checkSerialInterface")
    loop = function(source, "loop")
    mesh_h = (ROOT / "examples/companion_radio/MyMesh.h").read_text(encoding="utf-8")
    on_removed = block(mesh_h, "void onContactRemoved(")
    base_h = (ROOT / "src/helpers/BaseChatMesh.h").read_text(encoding="utf-8")
    base = (ROOT / "src/helpers/BaseChatMesh.cpp").read_text(encoding="utf-8")
    iterator = block(base_h, "class ContactsIterator {") + ";"
    contact_sync = "\n".join([
        block(base, "ContactsIterator BaseChatMesh::startContactsIterator("),
        block(base, "bool ContactsIterator::hasNext("),
        block(base, "bool BaseChatMesh::removeContact("),
        block(source, "bool MyMesh::writeContactRespFrame("),
        function(source, "tryStartContactSync"),
    ])
    get_contacts = block(source, "if (cmd_frame[0] == CMD_GET_CONTACTS)")
    assert loop.index("sessionGeneration()") < loop.index("BaseChatMesh::loop()")
    assert "offline_queue" not in reset.split("// cmd_frame")[0]
    harness = r'''
#include <cassert>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <vector>
#define SMARTUI_CONNECTION_SELECTOR 1
#define CMD_GET_CONTACTS 4
#define ERR_CODE_BAD_STATE 4
#define RESP_CODE_CONTACTS_START 2
#define PUB_KEY_SIZE 32
#define MAX_PATH_SIZE 64
#define MAX_ANON_CONTACTS 8
#define RESP_CODE_CONTACT 3
#define RESP_CODE_END_OF_CONTACTS 4
static unsigned freed=0;
static unsigned api_resets=0;
void resetSmartUiCliSession() { ++api_resets; }
void checked_free(void* p) {
  for(unsigned i=0;i<4;++i) assert(static_cast<uint8_t*>(p)[i]==0);
  ++freed; std::free(p);
}
#define free checked_free
struct FakeSerial {
  uint32_t generation=1, next_generation=1;
  uint8_t next[8]={}; size_t next_len=0;
  bool busy=false, reject=false;
  std::vector<std::vector<uint8_t>> replies;
  uint32_t sessionGeneration() const {return generation;}
  size_t checkRecvFrame(uint8_t* out) {
    generation=next_generation; memcpy(out,next,next_len);
    size_t len=next_len; next_len=0; return len;
  }
  bool isWriteBusy() const {return busy;}
  size_t writeFrame(const uint8_t* data,size_t n) {
    assert(!busy);
    if(reject){reject=false;return 0;}
    replies.emplace_back(data,data+n);
    return n;
  }
};
struct FakeUi {bool connected=true; void setHasConnection(bool b){connected=b;}};
struct StrHelper {
  static void strzcpy(char* out,const char* in,size_t n){memcpy(out,in,n);}
};
struct ContactInfo {
  struct Identity {
    uint8_t pub_key[PUB_KEY_SIZE]={};
    bool matches(const Identity& other) const {
      return !memcmp(pub_key,other.pub_key,PUB_KEY_SIZE);
    }
  } id;
  bool isEmptySlot() const {return id.pub_key[0]==0;}
  uint8_t type=1,flags=0,out_path_len=0,out_path[MAX_PATH_SIZE]={};
  char name[32]={};
  uint32_t last_advert_timestamp=0,gps_lat=0,gps_lon=0,lastmod=0;
};
class BaseChatMesh;
''' + iterator + r'''
struct BaseChatMesh {
  ContactInfo contacts[MAX_ANON_CONTACTS+4];
  int num_contacts=MAX_ANON_CONTACTS;
  int getNumContacts() const {return num_contacts-MAX_ANON_CONTACTS;}
  int getTotalContactSlots() const {return num_contacts;}
  ContactsIterator startContactsIterator();
  virtual void onContactRemoved(int) {}
  bool removeContact(ContactInfo&);
  void add(uint8_t key,uint32_t time){
    auto& contact=contacts[num_contacts++];
    contact.id.pub_key[0]=key; contact.lastmod=time;
  }
};
struct MyMesh : BaseChatMesh {
  struct Cli { unsigned resets=0; void resetSession(){++resets;} } _local_cli;
  FakeSerial* _serial; FakeUi* _ui;
  uint32_t last_local_session_generation=1;
  bool _iter_started=true,_iter_start_pending=false;
  uint32_t _iter_filter_since=9,_most_recent_lastmod=8;
  uint32_t _iter_remaining=0,_iter_start_time=0;
  struct Clock {uint32_t now=100; uint32_t getCurrentTime() const{return now;}} clock;
  Clock* getRTCClock(){return &clock;}
  ''' + on_removed + r'''
  uint8_t app_target_ver=7; unsigned pending=5;
  uint8_t* sign_data=nullptr; uint32_t sign_data_len=0;
  uint8_t out_frame[176]={},cmd_frame[32]={};
  struct {uint8_t key[16];} send_scope;
  bool send_unscoped=true; ContactsIterator _iter{0};
  int offline_queue_len=2; uint8_t inbox[2]={41,42};
  unsigned handled=0, resets=0;
  void clearPendingReqs(){pending=0;++resets;}
  void writeErrFrame(uint8_t){assert(false);}
  bool writeContactRespFrame(uint8_t,const ContactInfo&);
  void tryStartContactSync();
  void handleCmdFrame(size_t len){
    ++handled; assert(len>0);
    if(cmd_frame[0]==22) app_target_ver=cmd_frame[1];
    ''' + get_contacts + r'''
  }
  void resetLocalAppSession(); void checkSerialInterface();
};
'''
    harness += contact_sync + "\n" + reset + "\n" + receive + r'''
int main(){
  FakeSerial serial; FakeUi ui; MyMesh m; m._serial=&serial; m._ui=&ui;
  memset(m.out_frame,0xee,sizeof m.out_frame);
  memset(m.cmd_frame,0x16,sizeof m.cmd_frame);
  memset(m.send_scope.key,0xcc,sizeof m.send_scope.key);
  m.sign_data=static_cast<uint8_t*>(malloc(4)); m.sign_data_len=4;
  memset(m.sign_data,0x77,4);
  m.resetLocalAppSession();
  assert(api_resets==1);
  assert(m._local_cli.resets==api_resets);
  assert(freed==1 && !m.sign_data && m.sign_data_len==0);
  assert(!m._iter_started && m._iter_filter_since==0 && m._most_recent_lastmod==0);
  assert(m.app_target_ver==0 && m.pending==0 && !m.send_unscoped && !ui.connected);
  assert(m.cmd_frame[0]==0x16 && m.offline_queue_len==2 && m.inbox[1]==42);
  for(auto c:m.out_frame) assert(c==0);
  for(auto c:m.send_scope.key) assert(c==0);
  // The first USB query establishes the epoch DURING checkRecvFrame.
  serial.next_generation=2; serial.next[0]=22;serial.next[1]=3;serial.next_len=2;
  m.checkSerialInterface();
  assert(m.app_target_ver==3 && m.handled==1 && m.resets==2 && api_resets==2);
  // APP_START belongs to the same connection: do not erase negotiated version.
  serial.next[0]=1;serial.next_len=1;
  m.checkSerialInterface();
  assert(m.app_target_ver==3 && m.handled==2 && m.resets==2 && api_resets==2);
  // Disconnect/reconnect can happen between UI loops, with no false-connected gap.
  serial.generation=serial.next_generation=4; m._iter_started=true;m.pending=1;
  serial.next[0]=22;serial.next[1]=4;serial.next_len=2;
  m.checkSerialInterface();
  assert(m.app_target_ver==4 && m.handled==3 && m.resets==3 && api_resets==3 && m.pending==0);
  assert(m.offline_queue_len==2 && m.inbox[0]==41);

  // Reject each of the three phases at the write boundary after the hint
  // said ready. No headerless list, no skipped contact, no false completion.
  auto get = [&](uint32_t since) {
    serial.next[0]=CMD_GET_CONTACTS; serial.next_len=5;
    memcpy(&serial.next[1],&since,4);
    m.checkSerialInterface();
  };
  m.add(1,10); m.add(2,20);
  serial.reject=true; get(0);
  assert(serial.replies.empty() && m._iter_start_pending && !m._iter_started);
  serial.busy=true; m.checkSerialInterface();
  assert(serial.replies.empty());
  serial.busy=false; m.checkSerialInterface();
  assert(serial.replies.size()==1 && serial.replies[0]==std::vector<uint8_t>({2,2,0,0,0}));
  serial.reject=true; m.checkSerialInterface();
  assert(serial.replies.size()==1 && m._most_recent_lastmod==0);
  m.checkSerialInterface(); m.checkSerialInterface();
  assert(serial.replies.size()==3 && serial.replies[1].size()==148);
  assert(serial.replies[1][0]==3 && serial.replies[1][1]==1 && serial.replies[2][1]==2);
  serial.reject=true; m.checkSerialInterface();
  assert(serial.replies.size()==3 && m._iter_started);
  m.checkSerialInterface(); m.checkSerialInterface();
  assert(serial.replies.size()==4 && serial.replies.back()==std::vector<uint8_t>({4,20,0,0,0}));
  assert(!m._iter_started && !m._iter_start_pending);
  // An unaccepted header, like an active cursor, belongs to one session only.
  serial.replies.clear();
  serial.busy=true; get(0); serial.busy=false;
  ++serial.next_generation;
  m.checkSerialInterface(); m.checkSerialInterface();
  assert(serial.replies.empty() && !m._iter_started && !m._iter_start_pending);

  auto finish = [&]() {
    for(int i=0;i<10 && m._iter_started;++i) m.checkSerialInterface();
    assert(!m._iter_started && !m._iter_start_pending);
    assert(serial.replies.front()[0]==2 && serial.replies.back()[0]==4);
    uint32_t cursor=0; memcpy(&cursor,&serial.replies.back()[1],4);
    return cursor;
  };
  auto keys = [&]() {
    std::vector<uint8_t> result;
    for(const auto& frame:serial.replies) if(frame[0]==3) result.push_back(frame[1]);
    return result;
  };

  // An edit in the same RTC second as END must be visible by key on the
  // next delta. The original value was delivered before the edit.
  m.contacts[MAX_ANON_CONTACTS].lastmod=20;
  m.contacts[MAX_ANON_CONTACTS].flags=9;
  get(20);
  assert(finish()==20 && keys()==std::vector<uint8_t>({1,2}));
  assert(serial.replies[1][34]==9);
  serial.replies.clear(); get(21);
  assert(finish()==0 && keys().empty());
  // Already emitted A changes before a later B. An append cannot grow an
  // active stream. The next delta still finds A and the appended C.
  serial.replies.clear(); get(0); m.checkSerialInterface();
  m.contacts[MAX_ANON_CONTACTS].lastmod=101;
  m.contacts[MAX_ANON_CONTACTS+1].lastmod=102;
  m.add(3,103); m.clock.now=104;
  const uint32_t cursor=finish();
  assert(cursor==100 && keys()==std::vector<uint8_t>({1,2}));
  serial.replies.clear(); get(cursor);
  assert(finish()==103 && keys()==std::vector<uint8_t>({1,2,3}));
  // A was emitted. Reject B, compact out A, then retry at B's new index.
  serial.replies.clear(); get(0); m.checkSerialInterface();
  serial.reject=true; m.checkSerialInterface();
  ContactInfo victim=m.contacts[MAX_ANON_CONTACTS];
  assert(m.removeContact(victim));
  assert(finish()==103 && keys()==std::vector<uint8_t>({1,2,3}));
  // Deleting an anonymous slot must not move a saved contact into that slot.
  m.contacts[0].id.pub_key[0]=9;
  assert(m.removeContact(m.contacts[0]) && m.getNumContacts()==2);
  // Zero-stamped rows still belong in a full scan. Clock corrections must
  // not strand rows behind a cursor ahead of the RTC.
  m.contacts[MAX_ANON_CONTACTS].lastmod=0;
  m.clock.now=50;
  serial.replies.clear(); get(103);
  assert(finish()==50 && keys()==std::vector<uint8_t>({2,3}));
  serial.replies.clear();
  serial.next[0]=CMD_GET_CONTACTS; serial.next_len=1;
  m.checkSerialInterface(); m.clock.now=40;
  assert(finish()==0 && keys()==std::vector<uint8_t>({2,3}));
}
'''
    out = ROOT / "qa_outputs/connection-session"
    out.mkdir(parents=True, exist_ok=True)
    cpp = out / "session.cpp"
    binary = out / "session"
    cpp.write_text(harness, encoding="utf-8")
    if os.name == "nt":
        def linux(p):
            return "/mnt/" + p.drive[0].lower() + p.as_posix()[2:]
        build = ["wsl", "--exec", "g++", "-std=c++17", "-O1", linux(cpp), "-o", linux(binary)]
        run = ["wsl", "--exec", linux(binary)]
    else:
        cxx = shutil.which("g++") or shutil.which("clang++")
        if not cxx:
            raise SystemExit("C++ compiler required")
        build = [cxx, "-std=c++17", "-O1", str(cpp), "-o", str(binary)]
        run = [str(binary)]
    subprocess.run(build, check=True, timeout=60)
    subprocess.run(run, check=True, timeout=30)
    print("PASS actual MyMesh/API session reset, first-query preservation, reconnect, inbox retention and GET_CONTACTS backpressure, delta and compaction")


if __name__ == "__main__":
    main()
