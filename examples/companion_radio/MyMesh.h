#pragma once

#include <Arduino.h>
#include <Mesh.h>
#include <helpers/ui/AbstractUITask.h>
#include "SmartUiCli.h"
#include "RemoteCli.h"

/*------------ Frame Protocol --------------*/
#define FIRMWARE_VER_CODE 14

#ifndef FIRMWARE_BUILD_DATE
#define FIRMWARE_BUILD_DATE "3 Dec 2026"
#endif

#ifndef FIRMWARE_VERSION
#define FIRMWARE_VERSION "v1.19.0"
#endif

#ifndef UI_PHONE_GPS
#define UI_PHONE_GPS 0
#endif

#if defined(NRF52_PLATFORM) || defined(STM32_PLATFORM)
#include <InternalFileSystem.h>
#elif defined(RP2040_PLATFORM)
#include <LittleFS.h>
#elif defined(ESP32)
#include <SPIFFS.h>
#endif

#include "DataStore.h"
#include <helpers/CompanionNodePrefs.h>

#include <RTClib.h>
#include <helpers/ArduinoHelpers.h>
#include <helpers/BaseSerialInterface.h>
#include <helpers/DeferredSavePolicy.h>
#include <helpers/DeferredSaveResponseGate.h>
#include <helpers/OfflineQueueSync.h>
#include <helpers/CompanionResponse.h>
#include <helpers/PrefsTransaction.h>
#include <helpers/PeriodicAgcPolicy.h>
#if __has_include(<helpers/BoardLedControl.h>)
  #include <helpers/BoardLedControl.h>
#else
  // Allows this data-layer commit to compile before the display/runtime helper
  // commit is applied.  The real helper replaces these no-op fallbacks.
  inline bool meshcoreBoardLedsEnabled() { return true; }
  inline void meshcoreSetBoardLedsEnabled(bool) { }
#endif
#include <helpers/IdentityStore.h>
#include <helpers/SimpleMeshTables.h>
#include <helpers/StaticPoolPacketManager.h>
#include <target.h>

/* ---------------------------------- CONFIGURATION ------------------------------------- */

#ifndef LORA_FREQ
#define LORA_FREQ 915.0
#endif
#ifndef LORA_BW
#define LORA_BW 250
#endif
#ifndef LORA_SF
#define LORA_SF 10
#endif
#ifndef LORA_CR
#define LORA_CR 5
#endif
#ifndef LORA_TX_POWER
#define LORA_TX_POWER 20
#endif
#ifndef MAX_LORA_TX_POWER
#define MAX_LORA_TX_POWER LORA_TX_POWER
#endif

#ifndef PHONE_GPS_STALE_MS
#define PHONE_GPS_STALE_MS 300000UL
#endif

#ifndef MAX_CONTACTS
#define MAX_CONTACTS 100
#endif

#ifndef OFFLINE_QUEUE_SIZE
#define OFFLINE_QUEUE_SIZE 16
#endif

#ifndef BLE_NAME_PREFIX
#define BLE_NAME_PREFIX "MeshCore-"
#endif

#include <helpers/BaseChatMesh.h>
#include <helpers/TransportKeyStore.h>
#include <helpers/MeshEventListener.h>

/* -------------------------------------------------------------------------------------- */

#define REQ_TYPE_GET_STATUS             0x01 // same as _GET_STATS
#define REQ_TYPE_KEEP_ALIVE             0x02
#define REQ_TYPE_GET_TELEMETRY_DATA     0x03

struct AdvertPath {
  uint8_t pubkey_prefix[7];
  uint8_t path_len;
  char    name[32];
  uint32_t recv_timestamp;
  uint8_t path[MAX_PATH_SIZE];
};

#ifndef NETWORK_STATUS_TABLE_SIZE
#define NETWORK_STATUS_TABLE_SIZE 16
#endif

#ifndef NETWORK_STATUS_MAX_AGE_SECS
#define NETWORK_STATUS_MAX_AGE_SECS (15 * 60)
#endif

#define NETWORK_STATUS_REPEATER              0x01
#define NETWORK_STATUS_CLIENT_REPEAT_UNKNOWN 0x02
#define NETWORK_STATUS_CHANNEL_TRAFFIC       0x04
#define NETWORK_STATUS_VIA_RELAY             0x08
#define NETWORK_STATUS_DIRECT                0x10

struct NetworkStatusEntry {
  uint8_t pubkey_prefix[7];
  char name[32];
  uint32_t heard_uptime_s;  // RAM-only. Never compared against wall time.
  int8_t snr_q4;
  int8_t rssi;
  uint8_t type;
  uint8_t flags;
  uint8_t path_len;
};

#ifndef RECENT_CHAT_TABLE_SIZE
  #if (defined(HELTEC_T114_WITH_DISPLAY) && defined(ST7789)) || defined(HELTEC_LORA_V4_TFT) || defined(HELTEC_LORA_V4_3_OLED) || defined(HELTEC_V4_R8_OLED)
    #define RECENT_CHAT_TABLE_SIZE 20
  #else
    #define RECENT_CHAT_TABLE_SIZE 12
  #endif
#endif

struct RecentChatEntry {
  uint32_t recv_timestamp;
  uint32_t revision;  // RAM-only arrival identity, independent of RTC and channel slot.
  uint8_t path_len;
  uint8_t flags;
  int8_t snr_q4;
  int8_t rssi;
  char origin[32];
  char text[160];
  // A channel slot can be reassigned by the app. Keep the immutable channel
  // key so the filtered history never acquires messages from its old owner.
  uint8_t channel_idx;
  uint8_t channel_identity[PUB_KEY_SIZE];
};

struct LinkTestStatus {
  bool active;
  bool done;
  bool has_target;
  char target[32];
  uint8_t sent;
  uint8_t ok;
  uint8_t failed;
  uint8_t total;
  uint16_t last_rtt_ms;
  uint16_t avg_rtt_ms;
  uint16_t timeout_ms;
  int8_t last_snr_q4;
  int8_t best_snr_q4;
  int8_t worst_snr_q4;
  int8_t last_rssi;
  uint8_t sent_direct;
};

class MyMesh : public BaseChatMesh, public DataStoreHost {
public:
  MyMesh(mesh::Radio &radio, mesh::RNG &rng, mesh::RTCClock &rtc, SimpleMeshTables &tables, DataStore& store, AbstractUITask* ui=NULL);

  // Returns false when identity storage or radio startup fails. Callers must
  // stop before enabling companion traffic and distinguish the failure cause.
  bool begin(bool has_display);
  bool isRadioStartupError() const { return _radio_startup_error; }
  void startInterface(BaseSerialInterface &serial);
  // Generic event listener (stock 1.19 UIs, extensions). SmartUI's richer UI
  // hooks remain separate (_ui) and its listener hooks are no-ops, avoiding
  // duplicate messages, notifications and unread-generation transitions.
  void setListener(MeshEventListener* listener) { _listener = listener; }

  const char *getNodeName();
  NodePrefs *getNodePrefs();
  uint32_t getBLEPin();

  void loop();
  void handleCmdFrame(size_t len);
  bool advert();
  uint16_t getAutoAdvertIntervalMins() const;
  bool cycleAutoAdvertInterval();
  bool supportsPeriodicAgcReset() const;
  void applyUiPrefsRuntime();
  bool commitPrefsOrRollback(const NodePrefs& before);
  // One bounded persistence attempt.  Callers decide whether a failed manual
  // shutdown is cancelled or an emergency shutdown proceeds regardless.
  bool flushPendingStorage();
#if SMARTUI_CONNECTION_SELECTOR
  bool validateLocalRadioSettings(float freq, float bw, uint8_t sf, uint8_t cr) const;
  bool applyLocalRadioSettings(float freq, float bw, uint8_t sf, uint8_t cr);
  bool localRadioSettingsHealthy() const;
  bool localRadioSettingsBusy();
  bool localRepeatFrequencyAllowed(uint32_t khz) const { return isValidClientRepeatFreq(khz); }
  void applyLocalAdvertInterval() { updateAutoAdvertTimer(); }
  // Upstream CLI names on CMD66. Arguments are validated by the caller; each
  // persists like the binary command with the same effect and rolls back RAM
  // when the save fails.
  bool setLocalNodeName(const char* name);
  bool setLocalBlePin(uint32_t pin);
  bool setLocalTxPower(int8_t dbm);
  bool setLocalTuning(float rx_delay, float airtime_factor);
  bool setLocalMultiAcks(uint8_t count);
  bool setLocalPathHashMode(uint8_t mode);
  bool setLocalRxBoostedGain(bool boosted, bool& supported);
  bool setLocalTimezoneMinutes(int16_t minutes);
  bool setRemoteCliPermission(const uint8_t pub_key[PUB_KEY_SIZE], bool enabled);
  // Returns only when pending contact changes could not be saved first.
  void rebootLocal();
  // A new local client must not inherit a previous client's iterator, signing
  // buffer or pending management requests. The radio/offline inbox is retained.
  void resetLocalAppSession();
  bool isCLIRescue() const { return _cli_rescue; }
  bool isStorageRecoveryRequired() const { return storage_recovery_required; }
#endif
  bool isPhoneGpsEnabled() const {
#if UI_PHONE_GPS == 1
    return _prefs.gps_source == GPS_SOURCE_PHONE;
#else
    return false;
#endif
  }
  bool isPhoneGpsFresh() const;
  uint32_t getPhoneGpsAgeSeconds() const;
  const char* getGpsSourceName() const;
  bool setGpsSource(uint8_t source, bool save = true);
  bool setPhoneGpsFix(int32_t lat, int32_t lon, int32_t alt = 0);
  bool getShareableLocation(double& lat, double& lon, double& alt) const;
  bool sendQuickReply(const char* text);
  const char* getQuickReplyOverride(uint8_t slot) const;
  bool setQuickReplyOverride(uint8_t slot, const char* text);
  int getQuickReplyChannelCount();
  int getQuickReplyContactCount();
  bool getQuickReplyChannel(uint16_t list_idx, uint8_t& channel_idx, ChannelDetails& channel);
  bool getQuickReplyContact(uint16_t list_idx, ContactInfo& contact);
  // Stable target APIs.  UI code should resolve the list selection once and
  // retain these immutable identifiers while the picker is open.
  bool sendQuickReplyToChannelId(uint8_t channel_idx, const char* text);
  bool sendQuickReplyToContactPubKey(const uint8_t pub_key[PUB_KEY_SIZE], const char* text);
  enum class QuickReplyStatus : uint8_t { Idle, Sent, Failed, Delivered };
  QuickReplyStatus takeQuickReplyStatus(const char* queued_text);
  // Compatibility wrappers for older UI implementations that still use list ordinals.
  bool sendQuickReplyToChannel(uint16_t list_idx, const char* text);
  bool sendQuickReplyToContact(uint16_t list_idx, const char* text);
  void enterCLIRescue() override;

  int  getRecentlyHeard(AdvertPath dest[], int max_num);
  int  getRecentNetworkStatus(NetworkStatusEntry dest[], int max_num,
                              uint32_t max_age_secs = NETWORK_STATUS_MAX_AGE_SECS,
                              uint8_t excluded_flags = 0);
  int  getRecentChannelMessages(RecentChatEntry dest[], int max_num);
  int  getRecentChannelMessagesForChannel(RecentChatEntry dest[], int max_num,
                                          const uint8_t secret[PUB_KEY_SIZE]);
  uint32_t getRecentChannelMessagesRevision() const { return recent_chat_revision; }
  bool startLinkTest();
  void getLinkTestStatus(LinkTestStatus& dest) const;
  unsigned long getChannelBusyTime() const { return channel_busy_ms; }

protected:
  float getAirtimeBudgetFactor() const override;
  int getInterferenceThreshold() const override;
  bool getCADEnabled() const override;
  int calcRxDelay(float score, uint32_t air_time) const override;
  uint32_t getRetransmitDelay(const mesh::Packet *packet) override;
  uint32_t getDirectRetransmitDelay(const mesh::Packet *packet) override;
  uint8_t getExtraAckTransmitCount() const override;
  bool filterRecvFloodPacket(mesh::Packet* packet) override;
  bool allowPacketForward(const mesh::Packet* packet) override;

  void sendFloodScoped(const TransportKey& scope, mesh::Packet* pkt, uint32_t delay_millis);
  void sendFloodScoped(const ContactInfo& recipient, mesh::Packet* pkt, uint32_t delay_millis=0) override;
  void sendFloodScoped(const mesh::GroupChannel& channel, mesh::Packet* pkt, uint32_t delay_millis=0) override;

  void logRxRaw(float snr, float rssi, const uint8_t raw[], int len) override;
  void logTx(mesh::Packet* packet, int len) override;
  void logTxFail(mesh::Packet* packet, int len) override;
  bool isAutoAddEnabled() const override;
  bool shouldAutoAddContactType(uint8_t type) const override;
  bool shouldOverwriteWhenFull() const override;
  uint8_t getAutoAddMaxHops() const override;
  void onContactsFull() override;
  void onContactOverwrite(const uint8_t* pub_key) override;
  void onContactRemoved(int idx) override {
    if (_iter_started) _iter.onRemoved(idx);
  }
  bool onContactPathRecv(ContactInfo& from, uint8_t* in_path, uint8_t in_path_len, uint8_t* out_path, uint8_t out_path_len, uint8_t extra_type, uint8_t* extra, uint8_t extra_len) override;
  void onDiscoveredContact(ContactInfo &contact, bool is_new, uint8_t path_len, const uint8_t* path) override;
  void onContactPathUpdated(const ContactInfo &contact) override;
  ContactInfo* processAck(const uint8_t *data) override;
  bool acceptedIncomingText() const override { return incoming_text_accepted; }
  bool queueMessage(const ContactInfo &from, uint8_t txt_type, mesh::Packet *pkt, uint32_t sender_timestamp,
                    const uint8_t *extra, int extra_len, const char *text);

  void onMessageRecv(const ContactInfo &from, mesh::Packet *pkt, uint32_t sender_timestamp,
                     const char *text) override;
  void onCommandDataRecv(const ContactInfo &from, mesh::Packet *pkt, uint32_t sender_timestamp,
                         const char *text) override;
  void onCLICommandFrameRecv(const ContactInfo &from, mesh::Packet *pkt, uint32_t sender_timestamp,
                            const char *text, size_t length, char* reply) override;
  void onSignedMessageRecv(const ContactInfo &from, mesh::Packet *pkt, uint32_t sender_timestamp,
                           const uint8_t *sender_prefix, const char *text) override;
  void onChannelMessageRecv(const mesh::GroupChannel &channel, mesh::Packet *pkt, uint32_t timestamp,
                            const char *text) override;
  void onChannelDataRecv(const mesh::GroupChannel &channel, mesh::Packet *pkt, uint16_t data_type,
                         const uint8_t *data, size_t data_len) override;

  uint8_t onContactRequest(const ContactInfo &contact, uint32_t sender_timestamp, const uint8_t *data,
                           uint8_t len, uint8_t *reply) override;
  void onContactResponse(const ContactInfo &contact, const uint8_t *data, uint8_t len) override;
  void onControlDataRecv(mesh::Packet *packet) override;
  void onRawDataRecv(mesh::Packet *packet) override;
  void onTraceRecv(mesh::Packet *packet, uint32_t tag, uint32_t auth_code, uint8_t flags,
                   const uint8_t *path_snrs, const uint8_t *path_hashes, uint8_t path_len) override;

  uint32_t calcFloodTimeoutMillisFor(uint32_t pkt_airtime_millis) const override;
  uint32_t calcDirectTimeoutMillisFor(uint32_t pkt_airtime_millis, uint8_t path_len) const override;
  void onSendTimeout() override;

  // DataStoreHost methods
  bool onContactLoaded(const ContactInfo& contact) override { return addContact(contact); }
  bool getContactForSave(uint32_t idx, ContactInfo& contact) override;
  bool onChannelLoaded(uint8_t channel_idx, const ChannelDetails& ch) override { return setChannel(channel_idx, ch); }
  bool getChannelForSave(uint8_t channel_idx, ChannelDetails& ch) override { return getChannel(channel_idx, ch); }

  void clearPendingReqs() {
    pending_login = 0;
    pending_status.clear();
    pending_telemetry.clear();
    pending_discovery.clear();
    pending_req.clear();
  }

public:
  bool takeInboxOverflow() {
    const bool missed = inbox_overflow;
    inbox_overflow = false;
    return missed;
  }
  bool savePrefs() override {
    _prefs.node_lat = isPhoneGpsEnabled() ? 0.0 : sensors.node_lat;
    _prefs.node_lon = isPhoneGpsEnabled() ? 0.0 : sensors.node_lon;
    if (!_store->savePrefs(_prefs)) return false;
    _prefs.clearDirty();
    return true;
  }

  const char* getPrefsSaveErrorText() const {
    // Short enough for the smallest display; codes identify the failed step,
    // not an unproven diagnosis such as "flash full" or "corrupt memory".
    switch (_store->getPrefsSaveError()) {
      case PrefsSaveError::NO_MEMORY: return "Нет RAM";
      case PrefsSaveError::SCRATCH_REMOVE: return "Запись: F1";
      case PrefsSaveError::SCRATCH_OPEN: return "Запись: F2";
      case PrefsSaveError::WRITE: return "Запись: F3";
      case PrefsSaveError::VERIFY_OPEN: return "Чтение: F4";
      case PrefsSaveError::VERIFY_PARSE: return "Проверка: F5";
      case PrefsSaveError::VERIFY_CONTENT: return "Проверка: F6";
      case PrefsSaveError::COMMIT: return "Запись: F7";
      default: return "Не сохранено";
    }
  }

  bool areBoardLedsEnabled() const { return _prefs.board_leds_enabled != 0; }
  bool setBoardLedsEnabled(bool enabled) {
    const NodePrefs before = _prefs;
    _prefs.board_leds_enabled = enabled ? 1 : 0;
    meshcoreSetBoardLedsEnabled(enabled);
    return commitPrefsOrRollback(before);
  }
  void toggleBoardLeds() { setBoardLedsEnabled(!areBoardLedsEnabled()); }

  bool isClientRepeatEnabled() const { return _prefs.isRepeatEn(); }
  bool setClientRepeatEnabled(bool enabled) {
    const NodePrefs before = _prefs;
    _prefs.setRepeatEn(enabled);
    return commitPrefsOrRollback(before);
  }
  bool toggleClientRepeat() { return setClientRepeatEnabled(!isClientRepeatEnabled()); }

  bool isUnreadLedEnabled() const { return _prefs.unread_led_enabled != 0; }
  bool setUnreadLedEnabled(bool enabled) {
    const NodePrefs before = _prefs;
    _prefs.unread_led_enabled = enabled ? 1 : 0;
    return commitPrefsOrRollback(before);
  }
  void toggleUnreadLed() { setUnreadLedEnabled(!isUnreadLedEnabled()); }

  bool areMsgPopupsEnabled() const { return _prefs.msg_popup_enabled != 0; }
  bool setMsgPopupsEnabled(bool enabled) {
    const NodePrefs before = _prefs;
    _prefs.msg_popup_enabled = enabled ? 1 : 0;
    return commitPrefsOrRollback(before);
  }
  void toggleMsgPopups() { setMsgPopupsEnabled(!areMsgPopupsEnabled()); }

#if ENV_INCLUDE_GPS == 1
  void applyGpsPrefs() {
    // gps_interval is a write-only manager option, not an enumerated sensor.
    // Managers without interval support return false without changing state.
    char interval[11];
    snprintf(interval, sizeof(interval), "%lu", (unsigned long)_prefs.gps_interval);
    sensors.setSettingValue("gps_interval", interval);
    _prefs.getGpsPrefs()->apply(sensors, /*preserve_session=*/true);
    // SmartUI phone GPS source: the receiver stays off whatever gps_enabled says.
    if (_prefs.gps_source != GPS_SOURCE_HW) sensors.setSettingValue("gps", "0");
  }
#endif

  // To check if there is pending work
  bool hasPendingWork() const;

#if SMARTUI_CONNECTION_SELECTOR
  int apiPeekOfflineFrame(uint8_t frame[], uint32_t& generation, uint8_t& flags) const;
  bool apiReceiveOfflineFrame(uint32_t generation);
#endif

private:
  mesh::Packet* createAdvertWithShareableLocation();
  void writeOKFrame();
  void writeErrFrame(uint8_t err_code);
  void writeDisabledFrame();
  bool writeContactRespFrame(uint8_t code, const ContactInfo &contact);
  void tryStartContactSync();
  bool updateContactFromFrame(ContactInfo &contact, uint32_t& last_mod, const uint8_t *frame, size_t len);
  bool addToOfflineQueue(const uint8_t frame[], int len,
                         uint32_t ui_generation = 0,
                         uint8_t ui_flags = UI_MSG_FLAG_NONE,
                         uint32_t room_sync_before = UINT32_MAX);
  int peekOfflineQueue(uint8_t frame[], uint32_t& ui_generation,
                       uint8_t& ui_flags) const;
  void commitOfflineQueue();
  uint32_t nextUiMessageGeneration();
  void scheduleContactsSave();
  int getBlobByKey(const uint8_t key[], int key_len, uint8_t dest_buf[]) override { 
    return _store->getBlobByKey(key, key_len, dest_buf);
  }
  bool putBlobByKey(const uint8_t key[], int key_len, const uint8_t src_buf[], int len) override {
    return _store->putBlobByKey(key, key_len, src_buf, len);
  }

  void checkCLIRescueCmd();
  void checkSerialInterface();
  bool isValidClientRepeatFreq(uint32_t f) const;
  uint8_t getRouteStatusFlags(uint8_t path_len) const;
  uint32_t networkStatusSeconds();
  void noteNetworkSample(const uint8_t* key, const char* name, uint8_t type,
                         uint8_t path_len, uint8_t flags);
  void noteNetworkStatus(const ContactInfo& contact, uint8_t path_len);
  void noteTrafficStatus(const char* name, uint8_t slot, uint8_t path_len, uint8_t flags);
  void noteChannelChat(const char* channel_name, mesh::Packet* pkt, const char* text,
                       uint8_t channel_idx);
  bool textMentionsNodeName(const char* text, const char* node_name);
  void sampleChannelBusy();
  void updateAutoAdvertTimer();
  void servicePeriodicAgcReset(bool allow_start);
  smartui::PeriodicAgcPolicy periodic_agc;

  // helpers, short-cuts
  bool saveChannels() { return _store->saveChannels(this); }
  bool saveContacts();

  DataStore* _store;
  NodePrefs _prefs;
  uint32_t pending_login;
  mesh::companion::PendingResponse<PUB_KEY_SIZE> pending_status, pending_telemetry;
  mesh::companion::PendingResponse<PUB_KEY_SIZE> pending_discovery, pending_req;
  BaseSerialInterface *_serial;
  AbstractUITask* _ui;
  MeshEventListener* _listener = nullptr;

  ContactsIterator _iter;
  uint32_t _iter_filter_since;
  uint32_t _iter_start_time;
  uint32_t _iter_remaining;
  uint32_t _most_recent_lastmod;
  uint32_t _active_ble_pin;
  bool _iter_started;
  bool _iter_start_pending = false;
  bool _cli_rescue;
  bool send_unscoped;   // force un-scoped flood (instead of using send_scope)
  char cli_command[80];
  uint8_t app_target_ver;
  // Called only after validation and local CLI dispatch. Do not inline its
  // larger native-command snapshots back into the lightweight dispatcher.
  void handleStandardCmdFrame(size_t length) __attribute__((noinline));
#if SMARTUI_CONNECTION_SELECTOR
  uint32_t last_local_session_generation = 0;
  smartui::SmartUiCli _local_cli;
  smartui::RemoteCli _remote_cli;
  static bool executeLocalCli(void* context, const char* command, char* reply, size_t capacity);
  void handleLocalCliFrame(size_t length);
#endif
  uint8_t *sign_data;
  uint32_t sign_data_len;
  mesh::storage::DeferredSavePolicy dirty_contacts;
  mesh::storage::DeferredSaveResponseGate contacts_save_response_gate;
  bool storage_recovery_required;
  bool _radio_startup_error = false;
  bool storage_recovery_error_pending;
  uint32_t next_ui_message_generation;

  TransportKey send_scope;

  uint8_t cmd_frame[MAX_FRAME_SIZE + 1];
  uint8_t out_frame[MAX_FRAME_SIZE + 1];
  CayenneLPP telemetry;

  struct Frame {
    uint8_t len;
    uint8_t buf[MAX_FRAME_SIZE];
    uint8_t ui_flags;
    uint32_t ui_generation;
    // Reuse alignment padding; UINT32_MAX means this is not a room post.
    uint32_t room_sync_before;

    bool isChannelMsg() const;
    bool isDisplayableDirectMsg() const;
  };
  static_assert(sizeof(Frame) <= MAX_FRAME_SIZE + 12, "inbox RAM budget");
  bool incoming_text_accepted = false;
  bool inbox_overflow = false;
  int offline_queue_len;
  Frame offline_queue[OFFLINE_QUEUE_SIZE];

  struct AckTableEntry {
    enum State : uint8_t { Free, Queued, Waiting, Confirmed };
    mesh::Packet* packet;  // held by the dispatcher, cleared before pool release
    uint32_t msg_sent;
    uint32_t ack;
    uint32_t session;
    uint32_t sent_at_or_trip;
    uint8_t recipient_pub_key[PUB_KEY_SIZE];
    State state;
    bool notify_app;
    bool notify_ui;
  };
  #define EXPECTED_ACK_TABLE_SIZE 8
  AckTableEntry expected_ack_table[EXPECTED_ACK_TABLE_SIZE] = {};
  int next_ack_idx = 0;
  int findAckSlot();
  mesh::Packet* submittedPacket(int queued_before);
  void recordExpectedAck(int slot, uint32_t expected_ack,
                         const uint8_t recipient_pub_key[PUB_KEY_SIZE], mesh::Packet* packet);
  void finishOutbound(mesh::Packet* packet, bool success);
  void serviceAckNotifications();
  mesh::Packet* quick_packet = nullptr;
  QuickReplyStatus quick_status = QuickReplyStatus::Idle;
  bool quick_delivered = false;
  uint8_t quick_channel_id = 0xff;
  uint8_t quick_channel_key[PUB_KEY_SIZE] = {};
  char quick_author[sizeof(_prefs.node_name)] = {};

  #define ADVERT_PATH_TABLE_SIZE   16
  AdvertPath advert_paths[ADVERT_PATH_TABLE_SIZE]; // circular table
  NetworkStatusEntry network_status[NETWORK_STATUS_TABLE_SIZE];
  // Mention disambiguation needs a stable per-message network snapshot. Keep
  // it in the long-lived mesh object instead of consuming ~1 KB of loop-task stack.
  NetworkStatusEntry mention_status_scratch[NETWORK_STATUS_TABLE_SIZE];
  RecentChatEntry recent_chat[RECENT_CHAT_TABLE_SIZE];
  uint32_t recent_chat_revision = 0;
  LinkTestStatus link_test;
  int8_t last_rx_snr_q4;
  int8_t last_rx_rssi;
  bool have_rx_sample = false;
  uint32_t network_clock_ms = 0;
  uint32_t network_clock_s = 0;
  int recent_chat_head;
  unsigned long channel_busy_ms;
  unsigned long channel_busy_sample_ms;
  unsigned long next_auto_advert;
  unsigned long phone_gps_last_update_ms;
};

extern MyMesh the_mesh;
