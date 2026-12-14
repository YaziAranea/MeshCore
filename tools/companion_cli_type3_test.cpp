// Template used by test_smartui_cli.py. Production methods are inserted, not
// reimplemented here. Spies replace encryption, RF, clocks, display and serial.
#include "CompanionFrameValidation.h"
#include "RemoteCli.h"
#include <helpers/TxtDataHelpers.h>
#include <helpers/UTF8Helpers.h>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

// EXTRACTED_CONSTANTS
#define MAX_FRAME_SIZE 176
#define SMARTUI_CONNECTION_SELECTOR 1
#define DISPLAY_CLASS TestDisplay
#define ADV_TYPE_CHAT 1
#define MESH_DEBUG_PRINTLN(...) do {} while (0)

static unsigned command_executions;
static std::string executed_command, executor_reply = "OK";
static bool executor_handles = true;
bool executeSmartUiCliCommand(const char* command, char* reply, size_t capacity) {
  ++command_executions; executed_command = command;
  snprintf(reply, capacity, "%s", executor_reply.c_str()); return executor_handles;
}
bool executeMeshCoreCliCommand(const char* command, char* reply, size_t capacity) {
  return executeSmartUiCliCommand(command, reply, capacity);
}
#define SMARTUI_VERSION "0.23"
#define FIRMWARE_VERSION "v1.19.0"
struct Board { const char* getManufacturerName() const { return "Test board"; } } board;

struct Identity { uint8_t pub_key[PUB_KEY_SIZE] = {1, 2, 3, 4, 5, 6}; };
struct ContactInfo {
  Identity id;
  uint8_t type = ADV_TYPE_CHAT;
  char name[32] = "Peer";
  uint8_t out_path[MAX_PATH_SIZE] = {}, out_path_len = OUT_PATH_UNKNOWN, flags = 0;
  uint32_t lastmod = 0, sync_since = 0;
  mutable uint32_t remote_cli_timestamp = 0;
  uint8_t secret[PUB_KEY_SIZE] = {};
  const uint8_t* getSharedSecret(const Identity&) const { return secret; }
  bool isRemoteCLIAllowed() const { return flags & 0x10; }
};
namespace mesh {
struct GroupChannel { uint8_t secret[PUB_KEY_SIZE] = {7}; };
struct Packet {
  bool flood = false;
  uint8_t path[MAX_PATH_SIZE] = {}, path_len = 2;
  std::vector<uint8_t> payload;
  bool isRouteFlood() const { return flood; }
  float getSNR() const { return 2.5f; }
  size_t getRawLength() const { return payload.size(); }
};
static uint8_t fake_digest = 0xac;
struct Utils {
  static void sha256(uint8_t* dest, size_t len, const uint8_t*, size_t,
                     const uint8_t*, size_t) { memset(dest, fake_digest, len); }
};
}
struct ChannelDetails { mesh::GroupChannel channel; char name[32] = "Public"; };
struct Clock {
  uint32_t now = 1000; unsigned unique_calls = 0;
  uint32_t getCurrentTime() const { return now; }
  uint32_t getCurrentTimeUnique() { ++unique_calls; return ++now; }
};
struct Millis { uint32_t now=777; uint32_t getMillis() const { return now; } };
struct Random { void random(uint8_t* dest, size_t n) { memset(dest, 1, n); } };
struct Radio { uint32_t getEstAirtimeFor(size_t) const { return 10; } };
struct BaseChatMesh {
  ContactInfo contacts[2]; int num_contacts = 1, matching_peer_indexes[1] = {0};
  Identity self_id; Clock clock; Random random; Radio radio; Radio* _radio = &radio;
  mesh::Packet outgoing, path_return;
  struct Manager {
    std::vector<mesh::Packet*> items;
    int getOutboundTotal() const { return static_cast<int>(items.size()); }
    mesh::Packet* getOutboundByIdx(int i) { return items.at(i); }
  } manager;
  Manager* _mgr=&manager;
  uint8_t temp_buf[MAX_PACKET_PAYLOAD] = {};
  unsigned datagrams = 0, flood_sends = 0, direct_sends = 0, path_returns = 0, rx_acks = 0;
  bool allocate_packet = true;
  uint32_t txt_send_timeout = 0;
  uint8_t last_extra_type = 0;
  Clock* getRTCClock() { return &clock; }
  Random* getRNG() { return &random; }
  uint32_t futureMillis(uint32_t value) { return 777 + value; }
  uint32_t calcFloodTimeoutMillisFor(uint32_t value) { return value + 100; }
  uint32_t calcDirectTimeoutMillisFor(uint32_t value, uint8_t) { return value + 50; }
  mesh::Packet* createDatagram(uint8_t type, const Identity&, const uint8_t*,
                               const uint8_t* data, size_t len) {
    assert(type == PAYLOAD_TYPE_TXT_MSG || type == PAYLOAD_TYPE_RESPONSE);
    if (!allocate_packet) return nullptr;
    ++datagrams; outgoing.payload.assign(data, data + len); return &outgoing;
  }
  mesh::Packet* createPathReturn(const Identity&, const uint8_t*, const uint8_t*,
                                 uint8_t, uint8_t type, const uint8_t*, size_t) {
    ++path_returns; last_extra_type = type; return &path_return;
  }
  void sendFloodScoped(const ContactInfo&, mesh::Packet* p, uint32_t = 0) { ++flood_sends; manager.items.push_back(p); }
  mesh::Packet* createGroupDatagram(uint8_t type, mesh::GroupChannel&, const uint8_t* data, size_t len) {
    assert(type == PAYLOAD_TYPE_GRP_TXT);
    if (!allocate_packet) return nullptr;
    outgoing.payload.assign(data, data + len); return &outgoing;
  }
  void sendFloodScoped(const mesh::GroupChannel&, mesh::Packet* p) { ++flood_sends; manager.items.push_back(p); }
  bool sendGroupMessage(uint32_t, mesh::GroupChannel&, const char*, const char*, size_t);
  void sendDirect(mesh::Packet* p, const uint8_t*, uint8_t, uint32_t = 0) { ++direct_sends; manager.items.push_back(p); }
  void sendAckTo(const ContactInfo&, const uint8_t*, size_t = 4) { ++rx_acks; }
  uint8_t onContactRequest(const ContactInfo&, uint32_t, const uint8_t*, size_t, uint8_t*) { return 0; }
  void onContactResponse(const ContactInfo&, const uint8_t*, size_t) {}
  void handleReturnPathRetry(const ContactInfo&, const uint8_t*, uint8_t) {}
  virtual void onMessageRecv(const ContactInfo&, mesh::Packet*, uint32_t, const char*) = 0;
  virtual bool acceptedIncomingText() const { return true; }
  virtual void onCommandDataRecv(const ContactInfo&, mesh::Packet*, uint32_t, const char*) = 0;
  virtual void onCliCommandMessage(const ContactInfo&, mesh::Packet*, uint32_t, const char*) {}
  virtual void onCLICommandRecv(const ContactInfo&, mesh::Packet*, uint32_t, const char*, char*);
  virtual void onCLICommandFrameRecv(const ContactInfo&, mesh::Packet*, uint32_t, const char*, size_t, char*);
  virtual void onSignedMessageRecv(const ContactInfo&, mesh::Packet*, uint32_t, const uint8_t*, const char*) = 0;
  void onPeerDataRecv(mesh::Packet*, uint8_t, int, const uint8_t*, uint8_t*, size_t);
  mesh::Packet* composeMsgPacket(const ContactInfo&, uint32_t, uint8_t, const char*, uint32_t&);
  int sendMessage(const ContactInfo&, uint32_t, uint8_t, const char*, uint32_t&, uint32_t&);
  int sendCommandData(const ContactInfo&, uint32_t, uint8_t, uint8_t, const char*, uint32_t&);
};
enum class UIEventType { contactMessage };
struct UI {
  unsigned messages = 0, notifications = 0;
  template<typename... Args> void newMsg(Args...) { ++messages; }
  void notify(UIEventType) { ++notifications; }
};
struct Serial {
  bool connected = true;
  bool accept = true, busy = false;
  uint32_t generation = 1;
  std::vector<std::vector<uint8_t>> frames;
  bool isConnected() const { return connected; }
  uint32_t sessionGeneration() const { return generation; }
  bool isWriteBusy() const { return busy; }
  size_t writeFrame(const uint8_t* data, size_t len) {
    if (!accept) return 0;
    frames.emplace_back(data, data + len);
    return len;
  }
};
struct MyMesh : BaseChatMesh {
  smartui::RemoteCli _remote_cli;
  struct Prefs { char node_name[32] = "Local node"; double freq = 869.618, bw = 62.5; unsigned sf = 8, cr = 8; } _prefs;
  struct Listener {
    void onACKRecv(uint32_t) {}
    void onMessageRecv(mesh::Packet*, const ContactInfo&, uint8_t, uint32_t, const char*) { }
    void onQueueSizeChanged(int) { }
  };
  Listener* _listener = nullptr;
  uint32_t before = 0x12345678;
  uint8_t cmd_frame[MAX_FRAME_SIZE + 1] = {}, out_frame[MAX_FRAME_SIZE + 1] = {};
  uint32_t after = 0x87654321;
  uint8_t app_target_ver = 3;
  UI ui; UI* _ui = &ui; Serial serial; Serial* _serial = &serial;
  Millis millis; Millis* _ms = &millis;
  int offline_queue_len = 0;
  bool queue_accepts = true, contact_exists = true;
  bool incoming_text_accepted = false, inbox_overflow = false;
  bool acceptedIncomingText() const override { return incoming_text_accepted; }
  unsigned ui_generations = 0, marks = 0, status_notes = 0;
  std::vector<uint8_t> queued;
  uint8_t queued_flags = 255; uint32_t queued_generation = 0;
  // EXTRACTED_ACK_STORAGE
  ChannelDetails channel;
  std::string last_channel_text;
  bool getChannel(uint8_t idx, ChannelDetails& dest) { dest=channel; return idx==0; }
  void noteChannelChat(const char*, mesh::Packet*, const char* text, uint8_t) { last_channel_text=text; }
  QuickReplyStatus takeQuickReplyStatus(const char*);
  bool sendQuickReplyToContactPubKey(const uint8_t*, const char*);
  bool sendQuickReplyToChannelId(uint8_t, const char*);
  void logTxFail(mesh::Packet*, int);
  ContactInfo* processAck(const uint8_t*);
  ContactInfo* checkConnectionsAck(const uint8_t*) { return nullptr; }
  void markConnectionActive(const ContactInfo&) { ++marks; }
  void noteNetworkStatus(const ContactInfo&, uint8_t) { ++status_notes; }
  void scheduleContactsSave() {}
  uint32_t nextUiMessageGeneration() { return ++ui_generations; }
  uint32_t room_before = UINT32_MAX;
  bool addToOfflineQueue(const uint8_t* data, int len, uint32_t generation, uint8_t flags,
                         uint32_t checkpoint = UINT32_MAX) {
    room_before = checkpoint;
    assert(len > 0 && len <= MAX_FRAME_SIZE);
    queued.assign(data, data + len); queued_flags = flags; queued_generation = generation;
    if (queue_accepts) ++offline_queue_len;
    return queue_accepts;
  }
  ContactInfo* lookupContactByPubKey(const uint8_t* key, size_t len) {
    return contact_exists && !memcmp(key, contacts[0].id.pub_key, len) ? &contacts[0] : nullptr;
  }
  void writeErrFrame(uint8_t code) { uint8_t frame[] = {1, code}; _serial->writeFrame(frame, 2); }
  static bool executeLocalCli(void*, const char*, char*, size_t);
  bool handleCommand(const char*, uint32_t, char*) { ++command_executions; return true; }
  bool queueMessage(const ContactInfo&, uint8_t, mesh::Packet*, uint32_t, const uint8_t*, int, const char*);
  void onMessageRecv(const ContactInfo&, mesh::Packet*, uint32_t, const char*) override;
  void onCommandDataRecv(const ContactInfo&, mesh::Packet*, uint32_t, const char*) override;
  void onCLICommandFrameRecv(const ContactInfo&, mesh::Packet*, uint32_t, const char*, size_t, char*) override;
  void onSignedMessageRecv(const ContactInfo&, mesh::Packet*, uint32_t, const uint8_t*, const char*) override;
  void handleCmdFrame(size_t);
};

// EXTRACTED_METHODS

static uint32_t u32(const uint8_t* p) { uint32_t value; memcpy(&value, p, 4); return value; }
static void guards(const MyMesh& mesh) {
  assert(mesh.before == 0x12345678 && mesh.after == 0x87654321);
  assert(mesh.out_frame[MAX_FRAME_SIZE] == 0);
}
static void send(MyMesh& mesh, uint8_t type, const std::string& text, uint8_t attempt = 2) {
  assert(text.size() + 13 <= MAX_FRAME_SIZE);
  memset(mesh.cmd_frame, 0xa5, sizeof(mesh.cmd_frame));
  mesh.cmd_frame[0] = CMD_SEND_TXT_MSG; mesh.cmd_frame[1] = type; mesh.cmd_frame[2] = attempt;
  const uint32_t app_timestamp = 42; memcpy(mesh.cmd_frame + 3, &app_timestamp, 4);
  memcpy(mesh.cmd_frame + 7, mesh.contacts[0].id.pub_key, 6);
  memcpy(mesh.cmd_frame + 13, text.data(), text.size());
  mesh.handleCmdFrame(13 + text.size()); guards(mesh);
}
static void receive(MyMesh& mesh, uint8_t type, bool flood, const std::string& text,
                    uint32_t timestamp = 123, uint8_t attempt = 2) {
  assert(text.size() <= MAX_TEXT_LEN);
  // Mesh supplies spare termination/padding bytes to onPeerDataRecv.
  uint8_t data[MAX_PACKET_PAYLOAD + 2] = {};
  memcpy(data, &timestamp, 4); data[4] = (type << 2) | (attempt & 3);
  memcpy(data + 5, text.data(), text.size());
  mesh::Packet packet; packet.flood = flood;
  mesh.onPeerDataRecv(&packet, PAYLOAD_TYPE_TXT_MSG, 0, mesh.contacts[0].secret,
                      data, 5 + text.size());
  assert(data[5 + text.size()] == 0); guards(mesh);
}
static std::string response(const MyMesh& mesh) {
  assert(mesh.outgoing.payload.size() > 5 && mesh.outgoing.payload[4] == (TXT_TYPE_CLI_DATA << 2));
  return std::string(mesh.outgoing.payload.begin() + 5, mesh.outgoing.payload.end());
}
int main() {
  static_assert(TXT_TYPE_CLI_COMMAND == 3, "Protocol14 text command wire value");
  unsigned cases = 0;
  {
    // The dispatcher owns acceptance; a different packet's completion must
    // not consume this draft. A fast ACK is distinct from TX completion.
    using Status = MyMesh::QuickReplyStatus;
    MyMesh m;
    const auto* key = m.contacts[0].id.pub_key;
    const char* text = "Hello";
    mesh::Packet other;
    assert(m.sendQuickReplyToContactPubKey(key, text));
    assert(!m.sendQuickReplyToChannelId(0, text));
    m.finishOutbound(&other, true);
    assert(m.takeQuickReplyStatus(text)==Status::Idle);
    m.logTxFail(&m.outgoing, 0);
    assert(m.takeQuickReplyStatus(text)==Status::Failed);
    assert(m.takeQuickReplyStatus(text)==Status::Idle);
    assert(m.sendQuickReplyToContactPubKey(key, text));
    m.finishOutbound(&m.outgoing, true);
    uint32_t ack = 0xacacacac;
    assert(m.processAck(reinterpret_cast<const uint8_t*>(&ack)));
    assert(m.takeQuickReplyStatus(text)==Status::Sent);
    assert(m.takeQuickReplyStatus(text)==Status::Delivered);
    assert(m.takeQuickReplyStatus(text)==Status::Idle);
    ++cases;
  }
  {
    using Status = MyMesh::QuickReplyStatus;
    MyMesh m;
    const char* text = "Hello";
    assert(m.sendQuickReplyToChannelId(0, text));
    assert(m.last_channel_text.empty());
    m.logTxFail(&m.outgoing, 0);
    assert(m.takeQuickReplyStatus(text)==Status::Failed && m.last_channel_text.empty());
    assert(m.sendQuickReplyToChannelId(0, text));
    ++m.channel.channel.secret[PUB_KEY_SIZE-1];
    m.finishOutbound(&m.outgoing, true);
    assert(m.takeQuickReplyStatus(text)==Status::Sent && m.last_channel_text.empty());
    assert(m.sendQuickReplyToChannelId(0, text));
    m.finishOutbound(&m.outgoing, true);
    assert(m.takeQuickReplyStatus(text)==Status::Sent && m.last_channel_text=="Local node: Hello");
    assert(m.takeQuickReplyStatus(text)==Status::Idle);
    ++cases;
  }
  {
    MyMesh m;
    auto submit = [&](uint8_t digest) {
      mesh::fake_digest = digest;
      send(m, TXT_TYPE_PLAIN, "Hello");
      assert(m.serial.frames.back()[0]==RESP_CODE_SENT);
      const auto ack=u32(m.serial.frames.back().data()+2);
      m.finishOutbound(&m.outgoing,true);
      return ack;
    };
    const auto slow=submit(1);
    for (uint8_t i=2; i<=8; ++i) {
      auto ack=submit(i);
      assert(m.processAck(reinterpret_cast<const uint8_t*>(&ack)));
      m.serviceAckNotifications();
      assert(m.serial.frames.back()[0]==PUSH_CODE_SEND_CONFIRMED);
    }
    submit(9);
    m.serial.frames.clear();
    m.millis.now+=31;
    m.serial.accept=false;
    assert(m.processAck(reinterpret_cast<const uint8_t*>(&slow)));
    m.serviceAckNotifications();
    assert(!m.processAck(reinterpret_cast<const uint8_t*>(&slow)));
    assert(m.serial.frames.empty());
    m.millis.now+=500; m.serial.accept=true; m.serviceAckNotifications();
    m.serviceAckNotifications();
    assert(m.serial.frames.size()==1);
    const auto& push=m.serial.frames.back();
    assert(push.size()==9 && push[0]==PUSH_CODE_SEND_CONFIRMED);
    assert(u32(push.data()+1)==slow && u32(push.data()+5)==31);
    auto stale=submit(10);
    assert(m.processAck(reinterpret_cast<const uint8_t*>(&stale)));
    m.serial.frames.clear();
    ++m.serial.generation; m.serviceAckNotifications();
    assert(m.serial.frames.empty());
    mesh::fake_digest=0xac;
    ++cases;
  }
  {
    MyMesh m; m.millis.now=UINT32_MAX-5000u;
    for (int i=0;i<EXPECTED_ACK_TABLE_SIZE;i++) {
      send(m,TXT_TYPE_PLAIN,"Test");
      m.finishOutbound(&m.outgoing,true);
    }
    const unsigned submitted=m.datagrams;
    send(m,TXT_TYPE_PLAIN,"Busy");
    assert(m.datagrams==submitted && m.serial.frames.back()[1]==ERR_CODE_TABLE_FULL);
    m.millis.now+=299999u; m.serviceAckNotifications(); assert(m.findAckSlot()<0);
    ++m.millis.now; m.serviceAckNotifications(); assert(m.findAckSlot()>=0);
    send(m,TXT_TYPE_PLAIN,"Again");
    m.finishOutbound(&m.outgoing,false);
    assert(m.expected_ack_table[0].state==MyMesh::AckTableEntry::Free);
    ++cases;
  }
  for (bool flood : {false, true}) for (bool room : {false, true}) {
    MyMesh mesh;
    mesh.contacts[0].sync_since = 80;
    mesh.queue_accepts = false;
    const uint8_t type = room ? TXT_TYPE_SIGNED_PLAIN : TXT_TYPE_PLAIN;
    const char* body = room ? "RoomHello" : "Hello";
    receive(mesh, type, flood, body, 90);
    assert(mesh.inbox_overflow && mesh.ui.messages == 1 && mesh.ui.notifications == 1);
    assert(mesh.rx_acks == 0 && mesh.path_returns == 0 && mesh.serial.frames.empty());
    assert(mesh.contacts[0].sync_since == 80);
    mesh.queue_accepts = true;
    receive(mesh, type, flood, body, 90, 3);
    assert(mesh.rx_acks + mesh.path_returns == 1 && mesh.serial.frames.size() == 1);
    assert(mesh.contacts[0].sync_since == (room ? 90u : 80u));
    assert(mesh.room_before == (room ? 80u : UINT32_MAX));
    ++cases;
  }
  for (uint8_t type : {TXT_TYPE_PLAIN, TXT_TYPE_CLI_DATA, TXT_TYPE_CLI_COMMAND}) {
    for (bool flood : {false, true}) {
      MyMesh mesh; mesh.contacts[0].out_path_len = flood ? OUT_PATH_UNKNOWN : 2;
      send(mesh, type, "get name");
      const auto& packet = mesh.outgoing.payload;
      assert(mesh.datagrams == 1 && packet.size() == 13 && packet[4] == ((type << 2) | 2));
      assert(std::string(packet.begin() + 5, packet.end()) == "get name");
      assert(mesh.flood_sends == unsigned(flood) && mesh.direct_sends == unsigned(!flood));
      const bool plain = type == TXT_TYPE_PLAIN;
      assert(u32(packet.data()) == (plain ? 42u : 1001u));
      assert(mesh.clock.unique_calls == unsigned(!plain));
      assert(mesh.serial.frames.size() == 1);
      const auto& response = mesh.serial.frames[0];
      assert(response.size() == 10 && response[0] == RESP_CODE_SENT && response[1] == unsigned(flood));
      assert(u32(response.data() + 2) == (plain ? 0xacacacacu : 0u));
      assert(mesh.next_ack_idx == int(plain));
      assert(u32(response.data() + 6) == (flood ? 110u : 60u));
      assert(mesh.txt_send_timeout == 777 + u32(response.data() + 6)); ++cases;
    }
    for (size_t n : {size_t(1), size_t(MAX_TEXT_LEN), size_t(MAX_TEXT_LEN + 1), size_t(MAX_FRAME_SIZE - 13)}) {
      MyMesh mesh; send(mesh, type, std::string(n, 'x'));
      assert(mesh.datagrams == unsigned(n <= MAX_TEXT_LEN));
      assert(mesh.serial.frames.back()[0] == (n <= MAX_TEXT_LEN ? RESP_CODE_SENT : 1));
      if (n > MAX_TEXT_LEN) assert(mesh.serial.frames.back()[1] == ERR_CODE_TABLE_FULL);
      ++cases;
    }
    for (bool flood : {false, true}) for (uint8_t app : {uint8_t(2), uint8_t(3)}) {
      MyMesh mesh; mesh.app_target_ver = app; mesh.serial.connected = false;
      receive(mesh, type, flood, "reboot");
      if (type == TXT_TYPE_CLI_COMMAND) {
        assert(response(mesh) == "Error: denied" && mesh.datagrams == 1);
        assert(mesh.queued.empty() && mesh.serial.frames.empty() && mesh.ui.messages == 0);
        assert(mesh.marks == 0 && mesh.status_notes == 0 && command_executions == 0);
        ++cases; continue;
      }
      const size_t prefix = app >= 3 ? 3 : 0;
      assert(mesh.queued[0] == (app >= 3 ? RESP_CODE_CONTACT_MSG_RECV_V3 : RESP_CODE_CONTACT_MSG_RECV));
      assert(!memcmp(mesh.queued.data() + 1 + prefix, mesh.contacts[0].id.pub_key, 6));
      assert(mesh.queued[7 + prefix] == (flood ? 2 : 255) && mesh.queued[8 + prefix] == type);
      assert(u32(mesh.queued.data() + 9 + prefix) == 123);
      assert(std::string(mesh.queued.begin() + 13 + prefix, mesh.queued.end()) == "reboot");
      const bool plain = type == TXT_TYPE_PLAIN;
      assert(mesh.ui.messages == unsigned(plain) && mesh.ui.notifications == unsigned(plain));
      assert(mesh.ui_generations == unsigned(plain));
      assert(mesh.queued_flags == (plain ? UI_MSG_FLAG_DIRECT : UI_MSG_FLAG_NONE));
      assert(mesh.queued_generation == unsigned(plain));
      assert(mesh.rx_acks == unsigned(plain && !flood));
      // Upstream 1.18 no longer sends an unsolicited path return for CLI_DATA.
      assert(mesh.path_returns == unsigned(flood && plain));
      assert(mesh.datagrams == 0 && mesh.serial.frames.empty());
      assert(mesh.marks == 1 && mesh.status_notes == 1); ++cases;
    }
  }
  for (const char* command : {"reboot", "set pin 123456", "ui set volume 1"}) {
    for (uint8_t flags : {uint8_t(0), uint8_t(0x10)}) {
      MyMesh mesh; mesh.contacts[0].flags = flags;
      const unsigned before = command_executions;
      receive(mesh, TXT_TYPE_CLI_COMMAND, true, command);
      assert(response(mesh) == (flags ? "OK" : "Error: denied"));
      assert(command_executions == before + unsigned(flags != 0));
      assert(mesh.serial.frames.empty() && mesh.queued.empty());
      assert(mesh.datagrams == 1 && mesh.path_returns == 0 && mesh.rx_acks == 0);
      assert(mesh.ui.messages == 0 && mesh.ui.notifications == 0); ++cases;
    }
  }
  for (uint8_t type : {TXT_TYPE_CLI_DATA, TXT_TYPE_CLI_COMMAND}) {
    MyMesh mesh;
    for (uint8_t attempt : {uint8_t(0), uint8_t(3), uint8_t(255)}) {
      const uint32_t before = mesh.clock.now;
      send(mesh, type, "get name", attempt);
      assert(mesh.outgoing.payload[4] == ((type << 2) | (attempt & 3)));
      assert(u32(mesh.outgoing.payload.data()) == before + 1);
      assert(mesh.next_ack_idx == 0 && u32(mesh.serial.frames.back().data() + 2) == 0);
      ++cases;
    }
  }
  for (size_t len = 0; len < 14; ++len) {
    MyMesh mesh; mesh.cmd_frame[0] = CMD_SEND_TXT_MSG; mesh.cmd_frame[1] = TXT_TYPE_CLI_COMMAND;
    mesh.handleCmdFrame(len);
    assert(mesh.serial.frames == std::vector<std::vector<uint8_t>>({{1, ERR_CODE_ILLEGAL_ARG}}));
    assert(mesh.datagrams == 0 && mesh.clock.unique_calls == 0); guards(mesh); ++cases;
  }
  {
    MyMesh mesh; mesh.cmd_frame[0] = CMD_SEND_TXT_MSG;
    mesh.handleCmdFrame(MAX_FRAME_SIZE + 1);
    assert(mesh.serial.frames == std::vector<std::vector<uint8_t>>({{1, ERR_CODE_ILLEGAL_ARG}}));
    assert(mesh.datagrams == 0); guards(mesh); ++cases;
  }
  for (size_t len = 0; len <= 5; ++len) {
    MyMesh mesh; uint8_t data[8] = {}; data[4] = TXT_TYPE_CLI_COMMAND << 2; mesh::Packet packet;
    mesh.onPeerDataRecv(&packet, PAYLOAD_TYPE_TXT_MSG, 0, mesh.contacts[0].secret, data, len);
    assert(mesh.queued.empty() && mesh.serial.frames.empty() && mesh.datagrams == 0);
    guards(mesh); ++cases;
  }
  for (size_t len = 6; len < 9; ++len) {
    MyMesh mesh; std::vector<uint8_t> data(len + 1, 0);
    data[4] = TXT_TYPE_SIGNED_PLAIN << 2; mesh::Packet packet;
    mesh.onPeerDataRecv(&packet, PAYLOAD_TYPE_TXT_MSG, 0, mesh.contacts[0].secret, data.data(), len);
    assert(mesh.queued.empty() && mesh.serial.frames.empty() && mesh.datagrams == 0);
    guards(mesh); ++cases;
  }
  {
    MyMesh mesh; receive(mesh, TXT_TYPE_CLI_COMMAND, false, std::string(MAX_TEXT_LEN, 'x'));
    assert(mesh.queued.empty() && response(mesh) == "Error: command too long");
    guards(mesh); ++cases;
  }
  {
    MyMesh mesh; mesh.queue_accepts = false;
    receive(mesh, TXT_TYPE_CLI_COMMAND, false, "poweroff");
    assert(mesh.serial.frames.empty() && mesh.ui.messages == 0 && mesh.ui.notifications == 0);
    guards(mesh); ++cases;
  }
  for (int mode = 0; mode < 4; ++mode) {
    MyMesh mesh;
    if (mode == 0) mesh.contact_exists = false;
    if (mode == 1) mesh.allocate_packet = false;
    send(mesh, mode == 2 ? 2 : mode == 3 ? 63 : TXT_TYPE_CLI_COMMAND, "get name");
    assert(mesh.serial.frames[0][0] == 1 && mesh.datagrams == 0 && mesh.next_ack_idx == 0);
    assert(mesh.serial.frames[0][1] == (mode == 0 ? ERR_CODE_NOT_FOUND :
      mode == 1 ? ERR_CODE_TABLE_FULL : ERR_CODE_UNSUPPORTED_CMD)); ++cases;
  }
  {
    MyMesh mesh; mesh.matching_peer_indexes[0] = -1;
    receive(mesh, TXT_TYPE_CLI_COMMAND, false, "get name");
    assert(mesh.queued.empty() && mesh.serial.frames.empty()); ++cases;
  }
  // Native remote execution preserves correlation, full contact permission and
  // timestamp ordering independently of retry bits. No app session/UI side effects.
  for (bool flood : {false, true}) {
    MyMesh mesh; mesh.contacts[0].flags = 0x10; mesh.contacts[0].out_path_len = flood ? OUT_PATH_UNKNOWN : 2;
    receive(mesh, TXT_TYPE_CLI_COMMAND, flood, "ab|get name", 1);
    assert(response(mesh) == "ab|> Local node" && mesh.contacts[0].remote_cli_timestamp == 1);
    assert(mesh.flood_sends == unsigned(flood) && mesh.direct_sends == unsigned(!flood));
    assert(mesh.queued.empty() && mesh.serial.frames.empty());
    const unsigned before = command_executions;
    receive(mesh, TXT_TYPE_CLI_COMMAND, flood, "cd|set volume 2", 2, 0);
    assert(response(mesh) == "cd|OK" && command_executions == before + 1);
    for (uint8_t attempt : {uint8_t(0), uint8_t(1), uint8_t(2), uint8_t(3)}) {
      receive(mesh, TXT_TYPE_CLI_COMMAND, flood, "ef|set volume 3", 2, attempt);
      assert(response(mesh) == "ef|Error: replay" && command_executions == before + 1); ++cases;
    }
    receive(mesh, TXT_TYPE_CLI_COMMAND, flood, "ef|set volume 3", 1);
    assert(response(mesh) == "ef|Error: replay");
    receive(mesh, TXT_TYPE_CLI_COMMAND, flood, "ef|set volume 3", 3);
    assert(response(mesh) == "ef|OK" && command_executions == before + 2);
    mesh.contacts[0].flags = 0x0e;  // Telemetry alone never grants CLI.
    receive(mesh, TXT_TYPE_CLI_COMMAND, flood, "ab|reboot", 4);
    assert(response(mesh) == "ab|Error: denied" && mesh.contacts[0].remote_cli_timestamp == 3);
    mesh.contacts[0].flags = 0x10;
    receive(mesh, TXT_TYPE_CLI_COMMAND, flood, "ab|reboot", 3);
    assert(response(mesh) == "ab|Error: replay");
    assert(mesh.ui.messages == 0 && mesh.ui.notifications == 0 && mesh.rx_acks == 0);
    ++cases;
  }
  for (const char* command : {"ui mode usb", "set connection ble", "ui wifi begin",
      "ui wifi cancel", "ui wifi ssid 61", "ui wifi password 62", "ui wifi save",
      "ui adc manual", "ui adc service start", "ui adc service stop", "adc preview 3300",
      "adc apply 3300", "set adc 1.5", "set adc.multiplier 1.5", "ui adc set 1.5",
      "get remote.cli aa", "set remote.cli aa on", "settings adc reset", "api wifi save", "wifi"}) {
    MyMesh mesh; mesh.contacts[0].flags = 0x10; const unsigned before = command_executions;
    receive(mesh, TXT_TYPE_CLI_COMMAND, false, std::string("ab|") + command);
    assert(response(mesh) == "ab|Error: local only" && command_executions == before); ++cases;
  }
  for (const auto& command : {std::string("ab|reboot\n"), std::string("ab|reboot\0set name x", 20),
      std::string("ab|\xc0\xaf"), std::string("a!|reboot"), std::string("ab|"), std::string("ab|x|y")}) {
    MyMesh mesh; mesh.contacts[0].flags = 0x10; const unsigned before = command_executions;
    receive(mesh, TXT_TYPE_CLI_COMMAND, false, command);
    // Upstream 1.19 BaseChatMesh drops invalid UTF-8 and non-zero bytes after the
    // terminator before any CLI parsing: no reply, nothing executed.
    const bool dropped_by_core = command.find('\0') != std::string::npos ||
                                 command.find('\xc0') != std::string::npos;
    if (dropped_by_core) assert(mesh.datagrams == 0 && command_executions == before);
    else assert(response(mesh).find("Error:") != std::string::npos && command_executions == before);
    assert(mesh.contacts[0].remote_cli_timestamp == 0); ++cases;
  }
  {
    MyMesh mesh; mesh.contacts[0].flags = 0x10;
    receive(mesh, TXT_TYPE_CLI_COMMAND, false, std::string("ab|reboot\0\0\0", 12));
    assert(response(mesh) == "ab|OK" && executed_command == "reboot"); ++cases;
  }
  for (size_t length : {size_t(156), size_t(157)}) {
    MyMesh mesh; mesh.contacts[0].flags = 0x10; const unsigned before = command_executions;
    receive(mesh, TXT_TYPE_CLI_COMMAND, false, "ab|" + std::string(length, 'x'));
    assert(response(mesh) == (length == 156 ? "ab|OK" : "ab|Error: command too long"));
    assert(command_executions == before + unsigned(length == 156)); ++cases;
  }
  for (size_t length : {size_t(156), size_t(157), size_t(500)}) {
    MyMesh mesh; mesh.contacts[0].flags = 0x10; executor_reply.assign(length, 'x');
    receive(mesh, TXT_TYPE_CLI_COMMAND, false, "ab|custom");
    assert(response(mesh) == (length == 156 ? "ab|" + executor_reply : "ab|Error: response too long"));
    assert(mesh.outgoing.payload.size() <= 5 + 159); ++cases;
  }
  executor_reply = "OK";
  {
    smartui::RemoteCli adapter;
    uint32_t high_water = 0;
    char reply[162]; memset(reply, 0x55, sizeof(reply));
    const unsigned before = command_executions;
    adapter.handle("set volume 1", 12, true, 1, high_water, reply, 160,
                   MyMesh::executeLocalCli, nullptr);
    assert(high_water == 0 && command_executions == before && reply[0] == 0x55);
    adapter.handle("ab|reboot", 9, false, 1, high_water, reply, 161,
                   MyMesh::executeLocalCli, nullptr);
    assert(std::string(reply) == "ab|Error: denied" && reply[161] == 0x55);
    assert(high_water == 0 && command_executions == before); ++cases;
  }
  for (const auto& value : {std::string("line\nbreak"), std::string("\xc0\xaf"), std::string()}) {
    MyMesh mesh; mesh.contacts[0].flags = 0x10; executor_reply = value;
    receive(mesh, TXT_TYPE_CLI_COMMAND, false, "ab|custom");
    assert(response(mesh) == "ab|Error: invalid response"); ++cases;
  }
  {
    MyMesh mesh; mesh.contacts[0].flags = 0x10; executor_reply = "Принято";
    receive(mesh, TXT_TYPE_CLI_COMMAND, false, "ab|set name Дача");
    assert(response(mesh) == "ab|Принято" && executed_command == "set name Дача"); ++cases;
  }
  executor_reply = "OK";
  {
    MyMesh mesh; mesh.num_contacts = 2;
    mesh.contacts[0].flags = mesh.contacts[1].flags = 0x10;
    mesh.contacts[1].id.pub_key[PUB_KEY_SIZE - 1] = 42;  // Same short prefix, distinct full key.
    receive(mesh, TXT_TYPE_CLI_COMMAND, false, "ab|set volume 1", 10);
    mesh.matching_peer_indexes[0] = 1;
    receive(mesh, TXT_TYPE_CLI_COMMAND, false, "ab|set volume 2", 1);
    assert(response(mesh) == "ab|OK");
    assert(mesh.contacts[0].remote_cli_timestamp == 10 && mesh.contacts[1].remote_cli_timestamp == 1);
    mesh.matching_peer_indexes[0] = 0;
    receive(mesh, TXT_TYPE_CLI_COMMAND, false, "ab|set volume 3", 2);
    assert(response(mesh) == "ab|Error: replay"); ++cases;
  }
  for (uint8_t type : {TXT_TYPE_PLAIN, TXT_TYPE_CLI_DATA}) {
    MyMesh mesh; mesh.contacts[0].flags = 0x10; const unsigned before = command_executions;
    receive(mesh, type, false, "reboot");
    assert(command_executions == before && mesh.contacts[0].remote_cli_timestamp == 0); ++cases;
  }
  printf("PASS production companion type3 RX/TX: %u cases; explicit permission, replay rejection, bounded native replies, local-only gates; types0/1 retained\n", cases);
}
