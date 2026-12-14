#include "MyMesh.h"
#include "CompanionUiLogic.h"
#include "CompanionFrameValidation.h"
#include "ChannelBusyPolicy.h"
#if defined(SMARTUI_CONNECTION_SELECTOR) && SMARTUI_CONNECTION_SELECTOR
#include "ConnectionController.h"
#include "SmartUiCli.h"
#endif

#include <Arduino.h> // needed for PlatformIO
#include <Mesh.h>
#include "helpers/radiolib/RXPowerSaving.h"
#include "helpers/radiolib/LoRaConfigValidation.h"
#include "RadioSettings.h"
#include <helpers/SmartUiBuildInfo.h>

#define CMD_APP_START                 1
#define CMD_SEND_TXT_MSG              2
#define CMD_SEND_CHANNEL_TXT_MSG      3
#define CMD_GET_CONTACTS              4 // with optional 'since' (for efficient sync)
#define CMD_GET_DEVICE_TIME           5
#define CMD_SET_DEVICE_TIME           6
#define CMD_SEND_SELF_ADVERT          7
#define CMD_SET_ADVERT_NAME           8
#define CMD_ADD_UPDATE_CONTACT        9
#define CMD_SYNC_NEXT_MESSAGE         10
#define CMD_SET_RADIO_PARAMS          11
#define CMD_SET_RADIO_TX_POWER        12
#define CMD_RESET_PATH                13
#define CMD_SET_ADVERT_LATLON         14
#define CMD_REMOVE_CONTACT            15
#define CMD_SHARE_CONTACT             16
#define CMD_EXPORT_CONTACT            17
#define CMD_IMPORT_CONTACT            18
#define CMD_REBOOT                    19
#define CMD_GET_BATT_AND_STORAGE      20   // was CMD_GET_BATTERY_VOLTAGE
#define CMD_SET_TUNING_PARAMS         21
#define CMD_DEVICE_QUERY              22
#define CMD_EXPORT_PRIVATE_KEY        23
#define CMD_IMPORT_PRIVATE_KEY        24
#define CMD_SEND_RAW_DATA             25
#define CMD_SEND_LOGIN                26
#define CMD_SEND_STATUS_REQ           27
#define CMD_HAS_CONNECTION            28
#define CMD_LOGOUT                    29 // 'Disconnect'
#define CMD_GET_CONTACT_BY_KEY        30
#define CMD_GET_CHANNEL               31
#define CMD_SET_CHANNEL               32
#define CMD_SIGN_START                33
#define CMD_SIGN_DATA                 34
#define CMD_SIGN_FINISH               35
#define CMD_SEND_TRACE_PATH           36
#define CMD_SET_DEVICE_PIN            37
#define CMD_SET_OTHER_PARAMS          38
#define CMD_SEND_TELEMETRY_REQ        39  // can deprecate this
#define CMD_GET_CUSTOM_VARS           40
#define CMD_SET_CUSTOM_VAR            41
#define CMD_GET_ADVERT_PATH           42
#define CMD_GET_TUNING_PARAMS         43
#define CMD_SET_PHONE_GPS_LEGACY      44   // accepted only when UI_PHONE_GPS is explicitly enabled
// NOTE: CMD range 45..49 parked, potentially for WiFi operations
#define CMD_SEND_BINARY_REQ           50
#define CMD_FACTORY_RESET             51
#define CMD_SEND_PATH_DISCOVERY_REQ   52
#define CMD_SET_FLOOD_SCOPE_KEY       54   // v8+
#define CMD_SEND_CONTROL_DATA         55   // v8+
#define CMD_GET_STATS                 56   // v8+, second byte is stats type
#define CMD_SEND_ANON_REQ             57
#define CMD_SET_AUTOADD_CONFIG        58
#define CMD_GET_AUTOADD_CONFIG        59
#define CMD_GET_ALLOWED_REPEAT_FREQ   60
#define CMD_SET_PATH_HASH_MODE        61
#define CMD_SEND_CHANNEL_DATA         62
#define CMD_SET_DEFAULT_FLOOD_SCOPE   63
#define CMD_GET_DEFAULT_FLOOD_SCOPE   64
#define CMD_SEND_RAW_PACKET           65
#define CMD_SET_PHONE_GPS             200  // non-upstream experimental SmartUI extension

// Stats sub-types for CMD_GET_STATS
#define STATS_TYPE_CORE               0
#define STATS_TYPE_RADIO              1
#define STATS_TYPE_PACKETS             2

#ifndef BOARD_LEDS_DEFAULT
#define BOARD_LEDS_DEFAULT 1
#endif

#ifndef DISABLE_LOW_BATTERY_SHUTDOWN
#define DISABLE_LOW_BATTERY_SHUTDOWN 0
#endif

#ifndef LOW_BATTERY_SHUTDOWN_DEFAULT_ENABLED
#define LOW_BATTERY_SHUTDOWN_DEFAULT_ENABLED (!DISABLE_LOW_BATTERY_SHUTDOWN)
#endif

#ifndef DEFAULT_NOTIFY_MODE
  #ifdef PIN_MSG_ALERT
    #define DEFAULT_NOTIFY_MODE NOTIFY_MODE_GPIO
  #else
    #define DEFAULT_NOTIFY_MODE NOTIFY_MODE_SILENT
  #endif
#endif

#ifndef DEFAULT_NOTIFY_GPIO_PIN
  #ifdef PIN_MSG_ALERT
    #define DEFAULT_NOTIFY_GPIO_PIN PIN_MSG_ALERT
  #else
    #define DEFAULT_NOTIFY_GPIO_PIN (-1)
  #endif
#endif

#ifndef UI_TONE_FALLBACK_TO_ALERT
#define UI_TONE_FALLBACK_TO_ALERT 1
#endif

#ifndef DEFAULT_NOTIFY_TONE_PIN
  #ifdef PIN_BUZZER
    #define DEFAULT_NOTIFY_TONE_PIN PIN_BUZZER
  #elif defined(PIN_MSG_TONE)
    #define DEFAULT_NOTIFY_TONE_PIN PIN_MSG_TONE
  #elif defined(PIN_MSG_ALERT) && UI_TONE_FALLBACK_TO_ALERT
    #define DEFAULT_NOTIFY_TONE_PIN PIN_MSG_ALERT
  #else
    #define DEFAULT_NOTIFY_TONE_PIN (-1)
  #endif
#endif

#ifndef DEFAULT_NOTIFY_VIBE_PIN
  #ifdef PIN_VIBRATION
    #define DEFAULT_NOTIFY_VIBE_PIN PIN_VIBRATION
  #else
    #define DEFAULT_NOTIFY_VIBE_PIN (-1)
  #endif
#endif

#ifndef DEFAULT_NOTIFY_TONE_ID
#define DEFAULT_NOTIFY_TONE_ID 0
#endif

#ifndef DEFAULT_NOTIFY_TONE_VOLUME
#define DEFAULT_NOTIFY_TONE_VOLUME 10
#endif

#ifndef DEFAULT_IMPORTANT_NOTIFY_MODE
  #ifdef PIN_MSG_ALERT
    #define DEFAULT_IMPORTANT_NOTIFY_MODE NOTIFY_MODE_ALL
  #elif defined(PIN_BUZZER) || defined(PIN_MSG_TONE)
    #define DEFAULT_IMPORTANT_NOTIFY_MODE NOTIFY_MODE_TONE
  #else
    #define DEFAULT_IMPORTANT_NOTIFY_MODE NOTIFY_MODE_SILENT
  #endif
#endif

#ifndef BLE_TIME_SYNC_ACCEPT_BACKWARD
  #define BLE_TIME_SYNC_ACCEPT_BACKWARD 0
#endif

#ifndef BLE_TIME_SYNC_MIN_UNIX
  #define BLE_TIME_SYNC_MIN_UNIX 1704067200UL
#endif

#ifndef BLE_TIME_SYNC_MAX_UNIX
  #define BLE_TIME_SYNC_MAX_UNIX 2208988800UL
#endif

#ifndef DEFAULT_NOTIFY_REPAIR_LEGACY
  #define DEFAULT_NOTIFY_REPAIR_LEGACY 0
#endif

#ifndef UI_MENTION_SHORT_NAME_AT_ONLY_CHARS
#define UI_MENTION_SHORT_NAME_AT_ONLY_CHARS 3
#endif

#ifndef UI_MENTION_REQUIRE_AT
#define UI_MENTION_REQUIRE_AT 0
#endif

#ifndef UI_MENTION_ALLOW_PLAIN_NODE_NAME
#define UI_MENTION_ALLOW_PLAIN_NODE_NAME 0
#endif

#ifndef UI_MENTION_ALLOW_PLAIN_FIRST_TOKEN
#define UI_MENTION_ALLOW_PLAIN_FIRST_TOKEN 1
#endif

#ifndef UI_MENTION_PLAIN_FIRST_TOKEN_MIN_CHARS
#define UI_MENTION_PLAIN_FIRST_TOKEN_MIN_CHARS 3
#endif

#ifndef UI_NOTIFY_ONLY_IMPORTANT_MESSAGES
#define UI_NOTIFY_ONLY_IMPORTANT_MESSAGES 0
#endif

static bool isValidAutoAdvertIntervalMins(uint16_t mins) {
  return smartui::validAutoAdvertInterval(mins);
}

static uint16_t nextAutoAdvertIntervalMins(uint16_t mins) {
  switch (mins) {
    case 0: return 15;
    case 15: return 30;
    case 30: return 60;
    case 60: return 120;
    case 120: return 180;
    default: return 0;
  }
}

bool MyMesh::textMentionsNodeName(const char* text, const char* node_name) {
  const smartui::MentionPolicy policy = {
    UI_MENTION_REQUIRE_AT != 0, UI_MENTION_SHORT_NAME_AT_ONLY_CHARS,
    UI_MENTION_ALLOW_PLAIN_NODE_NAME != 0, UI_MENTION_ALLOW_PLAIN_FIRST_TOKEN != 0,
    UI_MENTION_PLAIN_FIRST_TOKEN_MIN_CHARS
  };
  int recent_count = -1;
  return smartui::textMentionsNodeName(text, node_name, policy,
      [&](const char* at, bool allow_first_token, uint16_t own_rank) {
        ContactsIterator contacts = startContactsIterator();
        ContactInfo contact;
        while (contacts.hasNext(this, contact)) {
          if (!contact.name[0]) continue;
          if (smartui::mentionMatchRankAt(at, contact.name, allow_first_token) > own_rank) return false;
        }
        if (recent_count < 0) {
          recent_count = getRecentNetworkStatus(mention_status_scratch,
                                                NETWORK_STATUS_TABLE_SIZE,
                                                0xFFFFFFFFUL);
          if (recent_count < 0) recent_count = 0;
          if (recent_count > NETWORK_STATUS_TABLE_SIZE) recent_count = NETWORK_STATUS_TABLE_SIZE;
        }
        for (int i = 0; i < recent_count; i++) {
          const NetworkStatusEntry& entry = mention_status_scratch[i];
          if (entry.type != ADV_TYPE_REPEATER && entry.type != ADV_TYPE_CHAT) continue;
          if (smartui::mentionMatchRankAt(at, entry.name, allow_first_token) > own_rank) return false;
        }
        return true;
      });
}

#ifndef UI_FONT_PREF_MAX
  #if defined(UI_T096_PREMIUM_TFT)
    #define UI_FONT_PREF_MAX 19
  #elif (defined(HELTEC_T114_WITH_DISPLAY) && defined(ST7789)) || defined(HELTEC_LORA_V4_TFT)
    #define UI_FONT_PREF_MAX 14
  #else
    #define UI_FONT_PREF_MAX 5
  #endif
#endif

#define RESP_CODE_OK                  0
#define RESP_CODE_ERR                 1
#define RESP_CODE_CONTACTS_START      2  // first reply to CMD_GET_CONTACTS
#define RESP_CODE_CONTACT             3  // multiple of these (after CMD_GET_CONTACTS)
#define RESP_CODE_END_OF_CONTACTS     4  // last reply to CMD_GET_CONTACTS
#define RESP_CODE_SELF_INFO           5  // reply to CMD_APP_START
#define RESP_CODE_SENT                6  // reply to CMD_SEND_TXT_MSG
#define RESP_CODE_CONTACT_MSG_RECV    7  // a reply to CMD_SYNC_NEXT_MESSAGE (ver < 3)
#define RESP_CODE_CHANNEL_MSG_RECV    8  // a reply to CMD_SYNC_NEXT_MESSAGE (ver < 3)
#define RESP_CODE_CURR_TIME           9  // a reply to CMD_GET_DEVICE_TIME
#define RESP_CODE_NO_MORE_MESSAGES    10 // a reply to CMD_SYNC_NEXT_MESSAGE
#define RESP_CODE_EXPORT_CONTACT      11
#define RESP_CODE_BATT_AND_STORAGE    12 // a reply to a CMD_GET_BATT_AND_STORAGE
#define RESP_CODE_DEVICE_INFO         13 // a reply to CMD_DEVICE_QUERY
#define RESP_CODE_PRIVATE_KEY         14 // a reply to CMD_EXPORT_PRIVATE_KEY
#define RESP_CODE_DISABLED            15
#define RESP_CODE_CONTACT_MSG_RECV_V3 16 // a reply to CMD_SYNC_NEXT_MESSAGE (ver >= 3)
#define RESP_CODE_CHANNEL_MSG_RECV_V3 17 // a reply to CMD_SYNC_NEXT_MESSAGE (ver >= 3)
#define RESP_CODE_CHANNEL_INFO        18 // a reply to CMD_GET_CHANNEL
#define RESP_CODE_SIGN_START          19
#define RESP_CODE_SIGNATURE           20
#define RESP_CODE_CUSTOM_VARS         21
#define RESP_CODE_ADVERT_PATH         22
#define RESP_CODE_TUNING_PARAMS       23
#define RESP_CODE_STATS               24   // v8+, second byte is stats type
#define RESP_CODE_AUTOADD_CONFIG      25
#define RESP_ALLOWED_REPEAT_FREQ      26
#define RESP_CODE_CHANNEL_DATA_RECV   27
#define RESP_CODE_DEFAULT_FLOOD_SCOPE 28

#define MAX_CHANNEL_DATA_LENGTH       (MAX_FRAME_SIZE - 9)

#define SEND_TIMEOUT_BASE_MILLIS        500
#define FLOOD_SEND_TIMEOUT_FACTOR       16.0f
#define DIRECT_SEND_PERHOP_FACTOR       6.0f
#define DIRECT_SEND_PERHOP_EXTRA_MILLIS 250
#define LAZY_CONTACTS_WRITE_DELAY       5000
#define MAX_CONTACTS_WRITE_RETRY_DELAY  300000
#define MAX_DIRTY_CONTACTS_AGE          30000
#define CONTACTS_RESPONSE_DRAIN_LIMIT   1000

#define PUBLIC_GROUP_PSK                "izOH6cXN6mrJ5e26oRXNcg=="

// these are _pushed_ to client app at any time
#define PUSH_CODE_ADVERT                0x80
#define PUSH_CODE_PATH_UPDATED          0x81
#define PUSH_CODE_SEND_CONFIRMED        0x82
#define PUSH_CODE_MSG_WAITING           0x83
#define PUSH_CODE_RAW_DATA              0x84
#define PUSH_CODE_LOGIN_SUCCESS         0x85
#define PUSH_CODE_LOGIN_FAIL            0x86
#define PUSH_CODE_STATUS_RESPONSE       0x87
#define PUSH_CODE_LOG_RX_DATA           0x88
#define PUSH_CODE_TRACE_DATA            0x89
#define PUSH_CODE_NEW_ADVERT            0x8A
#define PUSH_CODE_TELEMETRY_RESPONSE    0x8B
#define PUSH_CODE_BINARY_RESPONSE       0x8C
#define PUSH_CODE_PATH_DISCOVERY_RESPONSE 0x8D
#define PUSH_CODE_CONTROL_DATA          0x8E   // v8+
#define PUSH_CODE_CONTACT_DELETED       0x8F // used to notify client app of deleted contact when overwriting oldest
#define PUSH_CODE_CONTACTS_FULL         0x90 // used to notify client app that contacts storage is full

#define ERR_CODE_UNSUPPORTED_CMD        1
#define ERR_CODE_NOT_FOUND              2
#define ERR_CODE_TABLE_FULL             3
#define ERR_CODE_BAD_STATE              4
#define ERR_CODE_FILE_IO_ERROR          5
#define ERR_CODE_ILLEGAL_ARG            6

#define MAX_SIGN_DATA_LEN               (8 * 1024) // 8K

// Auto-add config bitmask
// Bit 0: If set, overwrite oldest non-favourite contact when contacts file is full
// Bits 1-4: these indicate which contact types to auto-add when manual_contact_mode = 0x01
#define AUTO_ADD_OVERWRITE_OLDEST (1 << 0)  // 0x01 - overwrite oldest non-favourite when full
#define AUTO_ADD_CHAT             (1 << 1)  // 0x02 - auto-add Chat (Companion) (ADV_TYPE_CHAT)
#define AUTO_ADD_REPEATER         (1 << 2)  // 0x04 - auto-add Repeater (ADV_TYPE_REPEATER)
#define AUTO_ADD_ROOM_SERVER      (1 << 3)  // 0x08 - auto-add Room Server (ADV_TYPE_ROOM)
#define AUTO_ADD_SENSOR           (1 << 4)  // 0x10 - auto-add Sensor (ADV_TYPE_SENSOR)

void MyMesh::writeOKFrame() {
  uint8_t buf[1];
  buf[0] = RESP_CODE_OK;
  _serial->writeFrame(buf, 1);
}
void MyMesh::writeErrFrame(uint8_t err_code) {
  uint8_t buf[2];
  buf[0] = RESP_CODE_ERR;
  buf[1] = err_code;
  _serial->writeFrame(buf, 2);
}

void MyMesh::writeDisabledFrame() {
  uint8_t buf[1];
  buf[0] = RESP_CODE_DISABLED;
  _serial->writeFrame(buf, 1);
}

bool MyMesh::writeContactRespFrame(uint8_t code, const ContactInfo &contact) {
  int i = 0;
  out_frame[i++] = code;
  memcpy(&out_frame[i], contact.id.pub_key, PUB_KEY_SIZE);
  i += PUB_KEY_SIZE;
  out_frame[i++] = contact.type;
  out_frame[i++] = contact.flags;
  out_frame[i++] = contact.out_path_len;
  memcpy(&out_frame[i], contact.out_path, MAX_PATH_SIZE);
  i += MAX_PATH_SIZE;
  StrHelper::strzcpy((char *)&out_frame[i], contact.name, 32);
  i += 32;
  memcpy(&out_frame[i], &contact.last_advert_timestamp, 4);
  i += 4;
  memcpy(&out_frame[i], &contact.gps_lat, 4);
  i += 4;
  memcpy(&out_frame[i], &contact.gps_lon, 4);
  i += 4;
  memcpy(&out_frame[i], &contact.lastmod, 4);
  i += 4;
  return _serial->writeFrame(out_frame, i) == static_cast<size_t>(i);
}

void MyMesh::tryStartContactSync() {
  uint8_t reply[5] = {RESP_CODE_CONTACTS_START};
  const uint32_t count = getNumContacts(); // total, NOT filtered count
  memcpy(&reply[1], &count, 4);
  if (_serial->writeFrame(reply, sizeof(reply)) != sizeof(reply)) return;

  _iter = startContactsIterator();
  _iter_remaining = count; // Don't grow a running list as new contacts arrive.
  _iter_start_time = getRTCClock()->getCurrentTime();
  // A cursor ahead of the RTC (for example after a correction) cannot
  // safely filter a delta. Fall back to a complete list.
  if (_iter_filter_since > _iter_start_time) _iter_filter_since = 0;
  _most_recent_lastmod = 0;
  _iter_start_pending = false;
  _iter_started = true;
}

bool MyMesh::updateContactFromFrame(ContactInfo &contact, uint32_t& last_mod,
                                    const uint8_t *frame, size_t len) {
  companion::FrameReader reader(frame, len);
  uint8_t code = 0;
  if (!reader.readU8(code) || code != CMD_ADD_UPDATE_CONTACT ||
      !reader.readBytes(contact.id.pub_key, PUB_KEY_SIZE) ||
      !reader.readU8(contact.type) || !reader.readU8(contact.flags) ||
      !reader.readU8(contact.out_path_len)) {
    return false;
  }

  size_t path_bytes = 0;
  if (contact.out_path_len != OUT_PATH_UNKNOWN &&
      !companion::encodedPathByteLength(contact.out_path_len, MAX_PATH_SIZE, path_bytes)) {
    return false;
  }
  if (!reader.readBytes(contact.out_path, MAX_PATH_SIZE) ||
      !reader.readBytes(contact.name, sizeof(contact.name)) ||
      !reader.readBytes(&contact.last_advert_timestamp, sizeof(contact.last_advert_timestamp))) {
    return false;
  }
  // Names are a fixed-width wire field.  Never let a missing terminator escape
  // into later strlen/formatting calls.
  contact.name[sizeof(contact.name) - 1] = 0;
  contact.shared_secret_valid = false;

  if (reader.remaining() >= sizeof(contact.gps_lat) + sizeof(contact.gps_lon)) {
    if (!reader.readBytes(&contact.gps_lat, sizeof(contact.gps_lat)) ||
        !reader.readBytes(&contact.gps_lon, sizeof(contact.gps_lon))) {
      return false;
    }
    if (reader.remaining() >= sizeof(last_mod) &&
        !reader.readBytes(&last_mod, sizeof(last_mod))) {
      return false;
    }
  }
  return true;
}

bool MyMesh::Frame::isChannelMsg() const {
  return buf[0] == RESP_CODE_CHANNEL_MSG_RECV || buf[0] == RESP_CODE_CHANNEL_MSG_RECV_V3 ||
         buf[0] == RESP_CODE_CHANNEL_DATA_RECV;
}

bool MyMesh::Frame::isDisplayableDirectMsg() const {
  int txt_type_index;
  if (buf[0] == RESP_CODE_CONTACT_MSG_RECV_V3) {
    txt_type_index = 11;
  } else if (buf[0] == RESP_CODE_CONTACT_MSG_RECV) {
    txt_type_index = 8;
  } else {
    return false;
  }
  if (len <= txt_type_index) return false;
  return buf[txt_type_index] == TXT_TYPE_PLAIN ||
         buf[txt_type_index] == TXT_TYPE_SIGNED_PLAIN;
}

bool MyMesh::addToOfflineQueue(const uint8_t frame[], int len,
                               uint32_t ui_generation, uint8_t ui_flags,
                               uint32_t room_sync_before) {
  if (frame == NULL || len <= 0 || len > MAX_FRAME_SIZE) return false;
#if SMARTUI_CONNECTION_SELECTOR
  // Preserve local queue/UI generations without feeding the archived API.
  if (!ui_generation) ui_generation = nextUiMessageGeneration();
  if (!ui_generation) return false;  // never reuse an ID after counter exhaustion
#endif
  if (offline_queue_len >= OFFLINE_QUEUE_SIZE) {
    MESH_DEBUG_PRINTLN("WARN: offline_queue is full!");
    int pos = 0;
    while (pos < offline_queue_len) {
      if (offline_queue[pos].isChannelMsg()) {
        for (int i = pos; i < offline_queue_len - 1; i++) { // delete oldest channel msg from queue
          offline_queue[i] = offline_queue[i + 1];
        }
        MESH_DEBUG_PRINTLN("INFO: removed oldest channel message from queue.");
        offline_queue[offline_queue_len - 1].len = len;
        memcpy(offline_queue[offline_queue_len - 1].buf, frame, len);
        offline_queue[offline_queue_len - 1].ui_generation = ui_generation;
        offline_queue[offline_queue_len - 1].ui_flags = ui_flags;
        offline_queue[offline_queue_len - 1].room_sync_before = room_sync_before;
        return true;
      }
      pos++;
    }
    MESH_DEBUG_PRINTLN("INFO: no channel messages to remove from queue.");
    return false;
  } else {
    offline_queue[offline_queue_len].len = len;
    memcpy(offline_queue[offline_queue_len].buf, frame, len);
    offline_queue[offline_queue_len].ui_generation = ui_generation;
    offline_queue[offline_queue_len].ui_flags = ui_flags;
    offline_queue[offline_queue_len].room_sync_before = room_sync_before;
    offline_queue_len++;
    return true;
  }
}

int MyMesh::peekOfflineQueue(uint8_t frame[], uint32_t& ui_generation,
                             uint8_t& ui_flags) const {
  return mesh::companion::peekOfflineFrame(
      offline_queue, offline_queue_len, frame, ui_generation, ui_flags);
}

void MyMesh::commitOfflineQueue() {
  if (offline_queue_len && offline_queue[0].room_sync_before != UINT32_MAX)
    scheduleContactsSave();
  mesh::companion::commitOfflineFrame(offline_queue, offline_queue_len);
}

bool MyMesh::getContactForSave(uint32_t idx, ContactInfo& contact) {
  if (!getContactByIdx(idx, contact)) return false;
  if (contact.type != ADV_TYPE_ROOM || !contact.sync_since) return true;
  // The inbox lives in RAM. While a post is still queued, a reboot must
  // resume at or before it, even if another setting triggers a contacts save.
  // A shared six-byte wire prefix may only move the saved checkpoint BACK,
  // never advance another room. Leave the live cursor alone.
  for (int i = 0; i < offline_queue_len; ++i) {
    const Frame& frame = offline_queue[i];
    if (frame.room_sync_before >= contact.sync_since) continue;
    const unsigned key_offset = frame.buf[0] == RESP_CODE_CONTACT_MSG_RECV_V3 ? 4 : 1;
    if (frame.len >= key_offset + 6 &&
        memcmp(frame.buf + key_offset, contact.id.pub_key, 6) == 0)
      contact.sync_since = frame.room_sync_before;
  }
  return true;
}

uint32_t MyMesh::nextUiMessageGeneration() {
  if (next_ui_message_generation == UINT32_MAX) return 0;
  ++next_ui_message_generation;
  return next_ui_message_generation;
}

#if SMARTUI_CONNECTION_SELECTOR
int MyMesh::apiPeekOfflineFrame(uint8_t frame[], uint32_t& generation, uint8_t& flags) const {
  return peekOfflineQueue(frame, generation, flags);
}

bool MyMesh::apiReceiveOfflineFrame(uint32_t generation) {
  if (!generation) return false;
  for (int index = 0; index < offline_queue_len; ++index) {
    if (offline_queue[index].ui_generation != generation) continue;
    if (offline_queue[index].room_sync_before != UINT32_MAX) scheduleContactsSave();
    --offline_queue_len;
    for (int i = index; i < offline_queue_len; ++i) offline_queue[i] = offline_queue[i + 1];
    // Receipt only: no messageTransferState legacy read heuristic here.
    return true;
  }
  return false;
}
#endif

void MyMesh::scheduleContactsSave() {
  if (!dirty_contacts.pending()) contacts_save_response_gate.clear();
  dirty_contacts.schedule((uint32_t)_ms->getMillis(),
                          (uint32_t)LAZY_CONTACTS_WRITE_DELAY);
}

float MyMesh::getAirtimeBudgetFactor() const {
  return _prefs.airtime_factor;
}

int MyMesh::getInterferenceThreshold() const {
  return _prefs.interference_threshold;
}
bool MyMesh::getCADEnabled() const {
  return _prefs.cad_enabled != 0;
}

static bool validateCompanionRadioParams(float freq, float bw, uint8_t sf, uint8_t cr) {
#ifdef WRAPPER_CLASS
  return radio_driver.validateParams(freq, bw, sf, cr);
#else
  return validCompanionLoRaParams(freq, bw, sf, cr);
#endif
}

static bool setCompanionRadioParamsChecked(float freq, float bw, uint8_t sf, uint8_t cr) {
#ifdef WRAPPER_CLASS
  return radio_driver.setParamsChecked(freq, bw, sf, cr);
#else
  // Non-RadioLib transports keep their existing setParams contract.
  if (!validateCompanionRadioParams(freq, bw, sf, cr)) return false;
  radio_driver.setParams(freq, bw, sf, cr);
  return true;
#endif
}

static void applyCompanionRxPowerSaving(uint8_t sf, float bw) {
#ifdef WRAPPER_CLASS
  RxPowerSavingControl* control = &radio_driver;
  float canonical_bw;
  if (canonicalSX1262Bandwidth(bw, canonical_bw)) bw = canonical_bw;

  // setRxPowerSaving() rejects out-of-range periods without touching the
  // wrapper's state, so on any failure we must explicitly stand the duty cycle
  // down. Otherwise it would stay armed with the *previous* SF/BW timings -
  // e.g. SF5/BW500 yields rx=655us (below the 1ms minimum), and the radio would
  // keep sleeping in windows sized for SF11, missing every preamble.
  uint32_t rx_us = 0;
  uint32_t sleep_us = 0;
  // The driver rounds level windows differently from manual ones (SX1262).
  control->setRxPowerSavingLevel(RX_POWERSAVING_BALANCED_LEVEL);
  bool ok = calcRxPowerSavingLevel(RX_POWERSAVING_BALANCED_LEVEL, sf, bw,
                                   RX_POWERSAVING_PROFILE_PREAMBLE, &rx_us, &sleep_us,
                                   rxPowerSavingCaptureCost(control),
                                   rxPowerSavingTransition(control)) &&
            control->setRxPowerSaving(true, rx_us, sleep_us);
  if (!ok) {
    control->setRxPowerSaving(false, RX_POWERSAVING_DEFAULT_RX_US,
                              RX_POWERSAVING_DEFAULT_SLEEP_US);
  }
  MESH_DEBUG_PRINTLN("RX Power Saving: companion level=%u,preamble=%u,rx=%lu,sleep=%lu,%s",
                     (unsigned)RX_POWERSAVING_BALANCED_LEVEL,
                     (unsigned)RX_POWERSAVING_PROFILE_PREAMBLE,
                     (unsigned long)rx_us, (unsigned long)sleep_us,
                     ok ? "accepted" : "unavailable - continuous RX");
#else
  (void)sf;
  (void)bw;
#endif
}

int MyMesh::calcRxDelay(float score, uint32_t air_time) const {
  if (_prefs.rx_delay_base <= 0.0f) return 0;
  return (int)((pow(_prefs.rx_delay_base, 0.85f - score) - 1.0) * air_time);
}

uint32_t MyMesh::getRetransmitDelay(const mesh::Packet *packet) {
  uint32_t t = (_radio->getEstAirtimeFor(packet->getPathByteLen() + packet->payload_len + 2) * _prefs.tx_delay_factor);
  return getRNG()->nextInt(0, 5*t + 1);
}
uint32_t MyMesh::getDirectRetransmitDelay(const mesh::Packet *packet) {
  uint32_t t = (_radio->getEstAirtimeFor(packet->getPathByteLen() + packet->payload_len + 2) * _prefs.direct_tx_delay_factor);
  return getRNG()->nextInt(0, 5*t + 1);
}

uint8_t MyMesh::getExtraAckTransmitCount() const {
  return _prefs.multi_acks;
}

void MyMesh::logRxRaw(float snr, float rssi, const uint8_t raw[], int len) {
  int snr_q4 = (int)(snr * 4.0f);
  if (snr_q4 < -128) snr_q4 = -128;
  if (snr_q4 > 127) snr_q4 = 127;
  int rssi_i = (int)rssi;
  if (rssi_i < -128) rssi_i = -128;
  if (rssi_i > 127) rssi_i = 127;
  last_rx_snr_q4 = (int8_t)snr_q4;
  last_rx_rssi = (int8_t)rssi_i;
  have_rx_sample = true;

  if (_serial->isConnected() && len + 3 <= MAX_FRAME_SIZE) {
    int i = 0;
    out_frame[i++] = PUSH_CODE_LOG_RX_DATA;
    out_frame[i++] = last_rx_snr_q4;
    out_frame[i++] = last_rx_rssi;
    memcpy(&out_frame[i], raw, len);
    i += len;

    _serial->writeFrame(out_frame, i);
  }
}

bool MyMesh::isAutoAddEnabled() const {
  return (_prefs.manual_add_contacts & 1) == 0;
}

bool MyMesh::shouldAutoAddContactType(uint8_t contact_type) const {
  if ((_prefs.manual_add_contacts & 1) == 0) {
    return true;
  }

  uint8_t type_bit = 0;
  switch (contact_type) {
    case ADV_TYPE_CHAT:
      type_bit = AUTO_ADD_CHAT;
      break;
    case ADV_TYPE_REPEATER:
      type_bit = AUTO_ADD_REPEATER;
      break;
    case ADV_TYPE_ROOM:
      type_bit = AUTO_ADD_ROOM_SERVER;
      break;
    case ADV_TYPE_SENSOR:
      type_bit = AUTO_ADD_SENSOR;
      break;
    default:
      return false;  // Unknown type, don't auto-add
  }

  return (_prefs.autoadd_config & type_bit) != 0;
}

bool MyMesh::shouldOverwriteWhenFull() const {
  return (_prefs.autoadd_config & AUTO_ADD_OVERWRITE_OLDEST) != 0;
}

uint8_t MyMesh::getAutoAddMaxHops() const {
  return _prefs.autoadd_max_hops;
}

void MyMesh::onContactOverwrite(const uint8_t* pub_key) {
    _store->deleteBlobByKey(pub_key, PUB_KEY_SIZE); // delete from storage
  if (_serial && _serial->isConnected()) {
    out_frame[0] = PUSH_CODE_CONTACT_DELETED;
    memcpy(&out_frame[1], pub_key, PUB_KEY_SIZE);
    _serial->writeFrame(out_frame, 1 + PUB_KEY_SIZE);
  }
}

void MyMesh::onContactsFull() {
  if (_serial && _serial->isConnected()) {
    out_frame[0] = PUSH_CODE_CONTACTS_FULL;
    _serial->writeFrame(out_frame, 1);
  }
}

void MyMesh::onDiscoveredContact(ContactInfo &contact, bool is_new, uint8_t path_len, const uint8_t* path) {
  noteNetworkStatus(contact, path_len);

  if (_serial->isConnected()) {
    if (is_new) {
      writeContactRespFrame(PUSH_CODE_NEW_ADVERT, contact);
    } else {
      out_frame[0] = PUSH_CODE_ADVERT;
      memcpy(&out_frame[1], contact.id.pub_key, PUB_KEY_SIZE);
      _serial->writeFrame(out_frame, 1 + PUB_KEY_SIZE);
    }
  } else {
#ifdef DISPLAY_CLASS
    if (_ui) _ui->notify(UIEventType::newContactMessage);
#endif
  }

  // add inbound-path to mem cache
  if (path && mesh::Packet::isValidPathLen(path_len)) {  // check path is valid
    AdvertPath* p = advert_paths;
    uint32_t oldest = 0xFFFFFFFF;
    for (int i = 0; i < ADVERT_PATH_TABLE_SIZE; i++) {   // check if already in table, otherwise evict oldest
      if (memcmp(advert_paths[i].pubkey_prefix, contact.id.pub_key, sizeof(AdvertPath::pubkey_prefix)) == 0) {
        p = &advert_paths[i];   // found
        break;
      }
      if (advert_paths[i].recv_timestamp < oldest) {
        oldest = advert_paths[i].recv_timestamp;
        p = &advert_paths[i];
      }
    }

    memcpy(p->pubkey_prefix, contact.id.pub_key, sizeof(p->pubkey_prefix));
    strcpy(p->name, contact.name);
    p->recv_timestamp = getRTCClock()->getCurrentTime();
    p->path_len = mesh::Packet::copyPath(p->path, path, path_len);
  }

  if (_listener) _listener->onDiscoveredContact(contact, is_new, path_len, path);
  if (!is_new) scheduleContactsSave(); // only contacts already in contacts[] are dirty
}

static int sort_by_recent(const void *a, const void *b) {
  return ((AdvertPath *) b)->recv_timestamp - ((AdvertPath *) a)->recv_timestamp;
}

int MyMesh::getRecentlyHeard(AdvertPath dest[], int max_num) {
  if (max_num > ADVERT_PATH_TABLE_SIZE) max_num = ADVERT_PATH_TABLE_SIZE;
  qsort(advert_paths, ADVERT_PATH_TABLE_SIZE, sizeof(advert_paths[0]), sort_by_recent);

  for (int i = 0; i < max_num; i++) {
    dest[i] = advert_paths[i];
  }
  return max_num;
}

uint32_t MyMesh::networkStatusSeconds() {
  // Sample at least once per millis() cycle and carry the fractional second.
  // No 64-bit division in the main loop, no expiry tied to RTC adjustments.
  const uint32_t elapsed = (uint32_t)millis() - network_clock_ms;
  if (elapsed >= 1000U) {
    const uint32_t seconds = elapsed / 1000U;
    network_clock_ms += seconds * 1000U;
    network_clock_s += seconds;
  }
  return network_clock_s;
}

uint8_t MyMesh::getRouteStatusFlags(uint8_t path_len) const {
  if (path_len == OUT_PATH_UNKNOWN) return NETWORK_STATUS_DIRECT;
  if (!mesh::Packet::isValidPathLen(path_len)) return 0;
  return (path_len & 63) == 0 ? NETWORK_STATUS_DIRECT : NETWORK_STATUS_VIA_RELAY;
}

void MyMesh::noteNetworkSample(const uint8_t* key, const char* name, uint8_t type,
                               uint8_t path_len, uint8_t flags) {
  if (!have_rx_sample || !name || !name[0]) return;
  // Move the updated row to the front. Equal-second entries keep their true
  // arrival order and a full table drops the least recently heard row.
  const size_t key_size = sizeof(network_status[0].pubkey_prefix);
  int slot = 0;
  while (slot < NETWORK_STATUS_TABLE_SIZE - 1 && network_status[slot].name[0] &&
         memcmp(network_status[slot].pubkey_prefix, key, key_size) != 0) {
    ++slot;
  }
  if (slot > 0) memmove(network_status + 1, network_status, slot * sizeof(network_status[0]));
  NetworkStatusEntry& entry = network_status[0];
  memcpy(entry.pubkey_prefix, key, key_size);
  StrHelper::strzcpy(entry.name, name, sizeof(entry.name));
  entry.heard_uptime_s = networkStatusSeconds();
  entry.snr_q4 = last_rx_snr_q4;
  entry.rssi = last_rx_rssi;
  entry.type = type;
  entry.path_len = path_len;
  entry.flags = flags | getRouteStatusFlags(path_len);
}

void MyMesh::noteNetworkStatus(const ContactInfo& contact, uint8_t path_len) {
  if (contact.type != ADV_TYPE_REPEATER && contact.type != ADV_TYPE_CHAT) return;
  noteNetworkSample(contact.id.pub_key, contact.name, contact.type, path_len,
                    contact.type == ADV_TYPE_REPEATER ? NETWORK_STATUS_REPEATER
                                                      : NETWORK_STATUS_CLIENT_REPEAT_UNKNOWN);
}

static uint32_t hashTrafficName(const char* name) {
  uint32_t h = 2166136261UL;
  while (name && *name) {
    h ^= (uint8_t)*name++;
    h *= 16777619UL;
  }
  return h;
}

static void splitChannelText(const char* fallback_name, const char* text,
                             char* origin, size_t origin_len, char* body, size_t body_len) {
  const char* sep = text ? strstr(text, ": ") : NULL;
  if (sep && sep > text) {
    size_t origin_copy = (size_t)(sep - text);
    if (origin_copy >= origin_len) origin_copy = origin_len - 1;
    memcpy(origin, text, origin_copy);
    origin[origin_copy] = 0;
    StrHelper::strzcpy(body, sep + 2, body_len);
  } else {
    StrHelper::strzcpy(origin, fallback_name, origin_len);
    StrHelper::strzcpy(body, text ? text : "", body_len);
  }
}

void MyMesh::noteTrafficStatus(const char* name, uint8_t slot, uint8_t path_len, uint8_t flags) {
  uint32_t name_hash = hashTrafficName(name);
  uint8_t key[7] = {'T', slot, (uint8_t)name_hash, (uint8_t)(name_hash >> 8),
                    (uint8_t)(name_hash >> 16), (uint8_t)(name_hash >> 24), path_len};
  noteNetworkSample(key, name, ADV_TYPE_NONE, path_len, flags);
}

int MyMesh::getRecentNetworkStatus(NetworkStatusEntry dest[], int max_num,
                                   uint32_t max_age_secs, uint8_t excluded_flags) {
  if (max_num > NETWORK_STATUS_TABLE_SIZE) max_num = NETWORK_STATUS_TABLE_SIZE;
  const uint32_t now = networkStatusSeconds();
  int count = 0;
  for (int i = 0; i < NETWORK_STATUS_TABLE_SIZE && count < max_num; i++) {
    if (network_status[i].name[0] == 0 || (network_status[i].flags & excluded_flags)) continue;
    const uint32_t age = now - network_status[i].heard_uptime_s;
    if (age > max_age_secs) continue;
    dest[count++] = network_status[i];
  }
  return count;
}

void MyMesh::noteChannelChat(const char* channel_name, mesh::Packet* pkt, const char* text,
                            uint8_t channel_idx) {
  recent_chat_head = (recent_chat_head + 1) % RECENT_CHAT_TABLE_SIZE;
  RecentChatEntry* entry = &recent_chat[recent_chat_head];
  entry->recv_timestamp = getRTCClock()->getCurrentTime();
  entry->path_len = pkt && pkt->isRouteFlood() ? pkt->path_len : OUT_PATH_UNKNOWN;
  entry->flags = getRouteStatusFlags(entry->path_len);
  entry->snr_q4 = pkt ? (int8_t)(pkt->getSNR() * 4) : 0;
  entry->rssi = pkt ? last_rx_rssi : 0;
  entry->channel_idx = 0xFF;
  memset(entry->channel_identity, 0, sizeof(entry->channel_identity));
  ChannelDetails channel;
  if (getChannel(channel_idx, channel)) {
    entry->channel_idx = channel_idx;
    static_assert(sizeof(channel.channel.secret) == sizeof(entry->channel_identity),
                  "Channel history identity must contain the full key");
    memcpy(entry->channel_identity, channel.channel.secret, sizeof(entry->channel_identity));
  }
  splitChannelText(channel_name, text, entry->origin, sizeof(entry->origin),
                   entry->text, sizeof(entry->text));
  if (++recent_chat_revision == 0) ++recent_chat_revision;
  entry->revision = recent_chat_revision;
}

int MyMesh::getRecentChannelMessages(RecentChatEntry dest[], int max_num) {
  return getRecentChannelMessagesForChannel(dest, max_num, nullptr);
}

int MyMesh::getRecentChannelMessagesForChannel(RecentChatEntry dest[], int max_num,
                                               const uint8_t secret[PUB_KEY_SIZE]) {
  if (dest == nullptr || max_num <= 0) return 0;
  if (max_num > RECENT_CHAT_TABLE_SIZE) max_num = RECENT_CHAT_TABLE_SIZE;
  int count = 0;
  for (int offset = 0; offset < RECENT_CHAT_TABLE_SIZE && count < max_num; offset++) {
    int i = recent_chat_head - offset;
    if (i < 0) i += RECENT_CHAT_TABLE_SIZE;
    if (recent_chat[i].text[0] == 0) continue;
    if (secret && (recent_chat[i].channel_idx == 0xFF ||
        memcmp(recent_chat[i].channel_identity, secret, PUB_KEY_SIZE) != 0)) continue;
    dest[count++] = recent_chat[i];
  }
  return count;
}

bool MyMesh::startLinkTest() {
  memset(&link_test, 0, sizeof(link_test));
  link_test.done = true;
  link_test.best_snr_q4 = -128;
  link_test.worst_snr_q4 = 127;
  return false;
}

void MyMesh::getLinkTestStatus(LinkTestStatus& dest) const {
  dest = link_test;
}

void MyMesh::onContactPathUpdated(const ContactInfo &contact) {
  out_frame[0] = PUSH_CODE_PATH_UPDATED;
  memcpy(&out_frame[1], contact.id.pub_key, PUB_KEY_SIZE);
  _serial->writeFrame(out_frame, 1 + PUB_KEY_SIZE); // NOTE: app may not be connected

  scheduleContactsSave();
}

ContactInfo*  MyMesh::processAck(const uint8_t *data) {
  if (_listener) {
    uint32_t ack_crc;
    memcpy(&ack_crc, data, sizeof(ack_crc));
    _listener->onACKRecv(ack_crc);
  }
  for (int i = 0; i < EXPECTED_ACK_TABLE_SIZE; i++) {
    AckTableEntry& entry = expected_ack_table[i];
    if (entry.state == AckTableEntry::Waiting && memcmp(data, &entry.ack, 4) == 0) {
      // Retire the RF wait exactly once. A refused serial write must not
      // consume its notification or make a duplicate ACK fire it twice.
      entry.sent_at_or_trip = static_cast<uint32_t>(_ms->getMillis()) - entry.msg_sent;
      if (entry.notify_ui) quick_delivered = true;
      entry.state = entry.notify_app ? AckTableEntry::Confirmed : AckTableEntry::Free;
      // Contact storage is mutable and compacts after deletion. Resolve the
      // immutable identity only when the ACK arrives instead of retaining a
      // pointer into that storage.
      return lookupContactByPubKey(expected_ack_table[i].recipient_pub_key, PUB_KEY_SIZE);
    }
  }
  return checkConnectionsAck(data);
}

int MyMesh::findAckSlot() {
  // Never evict an active wait or a notification blocked on its transport.
  for (int n = 0; n < EXPECTED_ACK_TABLE_SIZE; ++n) {
    const int i = (next_ack_idx + n) % EXPECTED_ACK_TABLE_SIZE;
    if (expected_ack_table[i].state == AckTableEntry::Free) return i;
  }
  return -1;
}

mesh::Packet* MyMesh::submittedPacket(int queued_before) {
  // StaticPoolPacketManager appends synchronously. Remember the packet, not
  // the queue ordinal: later priority scheduling can change the send order.
  return _mgr->getOutboundTotal() == queued_before + 1
      ? _mgr->getOutboundByIdx(queued_before) : nullptr;
}

void MyMesh::recordExpectedAck(int slot, uint32_t expected_ack,
                               const uint8_t recipient_pub_key[PUB_KEY_SIZE], mesh::Packet* packet) {
  AckTableEntry& entry = expected_ack_table[slot];
  entry.packet = packet;
  entry.state = AckTableEntry::Queued;
  entry.msg_sent = static_cast<uint32_t>(_ms->getMillis());
  entry.ack = expected_ack;
  entry.notify_app = _serial && _serial->isConnected();
  entry.notify_ui = false;
  entry.session = _serial ? _serial->sessionGeneration() : 0;
  memcpy(entry.recipient_pub_key, recipient_pub_key, PUB_KEY_SIZE);
  next_ack_idx = (slot + 1) % EXPECTED_ACK_TABLE_SIZE;
}

void MyMesh::finishOutbound(mesh::Packet* packet, bool success) {
  if (packet && quick_packet == packet) {
    quick_packet = nullptr;
    quick_status = success ? QuickReplyStatus::Sent : QuickReplyStatus::Failed;
  }
  for (auto& entry : expected_ack_table) {
    if (entry.state != AckTableEntry::Queued || entry.packet != packet) continue;
    entry.packet = nullptr;
    entry.sent_at_or_trip = static_cast<uint32_t>(_ms->getMillis());
    entry.state = success ? AckTableEntry::Waiting : AckTableEntry::Free;
    break;
  }
}

void MyMesh::serviceAckNotifications() {
  const uint32_t now = static_cast<uint32_t>(_ms->getMillis());
  bool attempted = false;
  for (auto& entry : expected_ack_table) {
    // Bound unanswered waits from actual TX, not from admission to the
    // duty-limited queue. Unsigned subtraction also covers clock rollover.
    if (entry.state == AckTableEntry::Waiting &&
        now - entry.sent_at_or_trip >= 300000UL) entry.state = AckTableEntry::Free;
    if (entry.state != AckTableEntry::Confirmed) continue;
    if (!_serial || !_serial->isConnected() || entry.session != _serial->sessionGeneration()) {
      entry.state = AckTableEntry::Free;   // never replay into another session
      continue;
    }
    if (attempted || _serial->isWriteBusy()) continue;
    attempted = true;
    uint8_t frame[9] = {PUSH_CODE_SEND_CONFIRMED};
    memcpy(frame + 1, &entry.ack, 4);
    memcpy(frame + 5, &entry.sent_at_or_trip, 4);
    if (_serial->writeFrame(frame, sizeof(frame)) == sizeof(frame))
      entry.state = AckTableEntry::Free;
  }
}

bool MyMesh::queueMessage(const ContactInfo &from, uint8_t txt_type, mesh::Packet *pkt,
                          uint32_t sender_timestamp, const uint8_t *extra, int extra_len, const char *text) {
  int i = 0;
  if (app_target_ver >= 3) {
    out_frame[i++] = RESP_CODE_CONTACT_MSG_RECV_V3;
    out_frame[i++] = (int8_t)(pkt->getSNR() * 4);
    out_frame[i++] = 0; // reserved1
    out_frame[i++] = 0; // reserved2
  } else {
    out_frame[i++] = RESP_CODE_CONTACT_MSG_RECV;
  }
  memcpy(&out_frame[i], from.id.pub_key, 6);
  i += 6; // just 6-byte prefix
  uint8_t path_len = out_frame[i++] = pkt->isRouteFlood() ? pkt->path_len : 0xFF;
  out_frame[i++] = txt_type;
  memcpy(&out_frame[i], &sender_timestamp, 4);
  i += 4;
  if (extra_len > 0) {
    memcpy(&out_frame[i], extra, extra_len);
    i += extra_len;
  }
  int tlen = strlen(text); // TODO: UTF-8 ??
  if (i + tlen > MAX_FRAME_SIZE) {
    tlen = MAX_FRAME_SIZE - i;
  }
  memcpy(&out_frame[i], text, tlen);
  i += tlen;

  const bool should_display = txt_type == TXT_TYPE_PLAIN || txt_type == TXT_TYPE_SIGNED_PLAIN;
  uint32_t ui_generation = 0;
#if defined(DISPLAY_CLASS) || SMARTUI_CONNECTION_SELECTOR
  // CLI data remains available to the companion app but is not a UI event.
  if (should_display) ui_generation = nextUiMessageGeneration();
#endif
  const bool queued = addToOfflineQueue(
      out_frame, i, ui_generation,
      should_display ? UI_MSG_FLAG_DIRECT : UI_MSG_FLAG_NONE,
      txt_type == TXT_TYPE_SIGNED_PLAIN ? from.sync_since : UINT32_MAX);
  if (!queued) inbox_overflow = true;

  if (queued && _serial->isConnected()) {
    uint8_t frame[1];
    frame[0] = PUSH_CODE_MSG_WAITING; // send push 'tickle'
    _serial->writeFrame(frame, 1);
  }

#ifdef DISPLAY_CLASS
  if (should_display && _ui) {
    _ui->newMsg(path_len, from.name, text, offline_queue_len,
                UI_MSG_FLAG_DIRECT, ui_generation, from.id.pub_key,
                PUB_KEY_SIZE);
    // If the app queue is saturated, preserve local visibility even while a
    // transport is connected: this message cannot be synced by this node.
    if (!_serial->isConnected() || !queued) {
      _ui->notify(UIEventType::contactMessage);
    }
  }
#endif
  if (_listener) {
    _listener->onMessageRecv(pkt, from, txt_type, sender_timestamp, text);
    _listener->onQueueSizeChanged(offline_queue_len);
  }
  return queued;
}

bool MyMesh::filterRecvFloodPacket(mesh::Packet* packet) {
  // REVISIT: try to determine which Region (from transport_codes[1]) that Sender is indicating for replies/responses
  //    if unknown, fallback to finding Region from transport_codes[0], the 'scope' used by Sender
  return false;
}

bool MyMesh::allowPacketForward(const mesh::Packet* packet) {
  return _prefs.isRepeatEn();
}

void MyMesh::sendFloodScoped(const TransportKey& scope, mesh::Packet* pkt, uint32_t delay_millis) {
  if (scope.isNull()) {
    sendFlood(pkt, delay_millis, _prefs.path_hash_mode + 1);
  } else {
    uint16_t codes[2];
    codes[0] = scope.calcTransportCode(pkt);
    codes[1] = 0;  // REVISIT: set to 'home' Region, for sender/return region?
    sendFlood(pkt, codes, delay_millis, _prefs.path_hash_mode + 1);
  }
}

void MyMesh::sendFloodScoped(const ContactInfo& recipient, mesh::Packet* pkt, uint32_t delay_millis) {
  // TODO: dynamic send_scope, depending on recipient and current 'home' Region
  if (send_unscoped) {
    sendFlood(pkt, delay_millis, _prefs.path_hash_mode + 1);  // app has explicitly requested un-scoped
  } else {
    TransportKey default_scope;
    memcpy(&default_scope.key, _prefs.default_scope_key, sizeof(default_scope.key));

    auto scope = send_scope.isNull() ? &default_scope : &send_scope;
    sendFloodScoped(*scope, pkt, delay_millis);
  }
}
void MyMesh::sendFloodScoped(const mesh::GroupChannel& channel, mesh::Packet* pkt, uint32_t delay_millis) {
  // TODO: have per-channel send_scope
  if (send_unscoped) {
    sendFlood(pkt, delay_millis, _prefs.path_hash_mode + 1);  // app has explicitly requested un-scoped
  } else {
    TransportKey default_scope;
    memcpy(&default_scope.key, _prefs.default_scope_key, sizeof(default_scope.key));

    auto scope = send_scope.isNull() ? &default_scope : &send_scope;
    sendFloodScoped(*scope, pkt, delay_millis);
  }
}

void MyMesh::onMessageRecv(const ContactInfo &from, mesh::Packet *pkt, uint32_t sender_timestamp,
                           const char *text) {
  markConnectionActive(from); // in case this is from a server, and we have a connection
  noteNetworkStatus(from, pkt && pkt->isRouteFlood() ? pkt->path_len : OUT_PATH_UNKNOWN);
  incoming_text_accepted = queueMessage(from, TXT_TYPE_PLAIN, pkt, sender_timestamp, NULL, 0, text);
}

void MyMesh::onCommandDataRecv(const ContactInfo &from, mesh::Packet *pkt, uint32_t sender_timestamp,
                               const char *text) {
  markConnectionActive(from); // in case this is from a server, and we have a connection
  noteNetworkStatus(from, pkt && pkt->isRouteFlood() ? pkt->path_len : OUT_PATH_UNKNOWN);
  queueMessage(from, TXT_TYPE_CLI_DATA, pkt, sender_timestamp, NULL, 0, text);
}

void MyMesh::onCLICommandFrameRecv(const ContactInfo &from, mesh::Packet *pkt, uint32_t sender_timestamp,
                                   const char *text, size_t length, char* reply) {
  (void)pkt;
#if SMARTUI_CONNECTION_SELECTOR
  _remote_cli.handle(text, length, from.isRemoteCLIAllowed(), sender_timestamp,
      from.remote_cli_timestamp, reply, smartui::RemoteCli::REPLY_CAPACITY,
      executeLocalCli, this);
#else
  (void)length;
  // Non-SmartUI companions retain the existing app notification behavior.
  markConnectionActive(from);
  noteNetworkStatus(from, pkt && pkt->isRouteFlood() ? pkt->path_len : OUT_PATH_UNKNOWN);
  queueMessage(from, TXT_TYPE_CLI_COMMAND, pkt, sender_timestamp, NULL, 0, text);
  reply[0] = 0;
#endif
}

void MyMesh::onSignedMessageRecv(const ContactInfo &from, mesh::Packet *pkt, uint32_t sender_timestamp,
                                 const uint8_t *sender_prefix, const char *text) {
  markConnectionActive(from);
  noteNetworkStatus(from, pkt && pkt->isRouteFlood() ? pkt->path_len : OUT_PATH_UNKNOWN);
  // BaseChatMesh advances the live cursor only on admission. Persist the
  // corresponding checkpoint when the companion accepts the queued frame.
  incoming_text_accepted = queueMessage(from, TXT_TYPE_SIGNED_PLAIN, pkt,
                                        sender_timestamp, sender_prefix, 4, text);
}

void MyMesh::onChannelMessageRecv(const mesh::GroupChannel &channel, mesh::Packet *pkt, uint32_t timestamp,
                                  const char *text) {
  int i = 0;
  if (app_target_ver >= 3) {
    out_frame[i++] = RESP_CODE_CHANNEL_MSG_RECV_V3;
    out_frame[i++] = (int8_t)(pkt->getSNR() * 4);
    out_frame[i++] = 0; // reserved1
    out_frame[i++] = 0; // reserved2
  } else {
    out_frame[i++] = RESP_CODE_CHANNEL_MSG_RECV;
  }

  uint8_t channel_idx = findChannelIdx(channel);
  out_frame[i++] = channel_idx;
  uint8_t path_len = out_frame[i++] = pkt->isRouteFlood() ? pkt->path_len : 0xFF;

  out_frame[i++] = TXT_TYPE_PLAIN;
  memcpy(&out_frame[i], &timestamp, 4);
  i += 4;
  int tlen = strlen(text); // TODO: UTF-8 ??
  if (i + tlen > MAX_FRAME_SIZE) {
    tlen = MAX_FRAME_SIZE - i;
  }
  memcpy(&out_frame[i], text, tlen);
  i += tlen;

#ifdef DISPLAY_CLASS
  const char* channel_name = "Unknown";
  ChannelDetails channel_details;
  if (getChannel(channel_idx, channel_details)) channel_name = channel_details.name;
  noteTrafficStatus(channel_name, channel_idx, path_len, NETWORK_STATUS_CHANNEL_TRAFFIC);
  noteChannelChat(channel_name, pkt, text, channel_idx);
  const char* mention_text = smartui::channelMentionBodyText(text);
  uint8_t ui_flags = textMentionsNodeName(mention_text, _prefs.node_name)
                         ? UI_MSG_FLAG_MENTION
                         : UI_MSG_FLAG_NONE;
#else
  const uint8_t ui_flags = UI_MSG_FLAG_NONE;
#endif
  const uint32_t ui_generation = nextUiMessageGeneration();

  const bool queued = addToOfflineQueue(out_frame, i, ui_generation, ui_flags);

  if (queued && _serial->isConnected()) {
    uint8_t frame[1];
    frame[0] = PUSH_CODE_MSG_WAITING; // send push 'tickle'
    _serial->writeFrame(frame, 1);
  } else {
#ifdef DISPLAY_CLASS
#if !UI_NOTIFY_ONLY_IMPORTANT_MESSAGES
    if (_ui) _ui->notify(UIEventType::channelMessage);
#endif
#endif
  }
#ifdef DISPLAY_CLASS
  if (_ui) {
    _ui->newMsg(path_len, channel_name, text, offline_queue_len, ui_flags,
                ui_generation, NULL, 0);
  }
#endif
  if (_listener) {
    ChannelDetails details = {};
    if (!getChannel(channel_idx, details)) strcpy(details.name, "Unknown");
    _listener->onChannelMessageRecv(pkt, details, text);
    _listener->onQueueSizeChanged(offline_queue_len);
  }
}

void MyMesh::onChannelDataRecv(const mesh::GroupChannel &channel, mesh::Packet *pkt, uint16_t data_type,
                               const uint8_t *data, size_t data_len) {
  if (data_len > MAX_CHANNEL_DATA_LENGTH) {
    MESH_DEBUG_PRINTLN("onChannelDataRecv: dropping payload_len=%d exceeds frame limit=%d",
                       (uint32_t)data_len, (uint32_t)MAX_CHANNEL_DATA_LENGTH);
    return;
  }

  int i = 0;
  out_frame[i++] = RESP_CODE_CHANNEL_DATA_RECV;
  out_frame[i++] = (int8_t)(pkt->getSNR() * 4);
  out_frame[i++] = 0; // reserved1
  out_frame[i++] = 0; // reserved2

  uint8_t channel_idx = findChannelIdx(channel);
  out_frame[i++] = channel_idx;
  out_frame[i++] = pkt->isRouteFlood() ? pkt->path_len : 0xFF;
  out_frame[i++] = (uint8_t)(data_type & 0xFF);
  out_frame[i++] = (uint8_t)(data_type >> 8);
  out_frame[i++] = (uint8_t)data_len;

  int copy_len = (int)data_len;
  if (copy_len > 0) {
    memcpy(&out_frame[i], data, copy_len);
    i += copy_len;
  }
  const bool queued = addToOfflineQueue(out_frame, i);

  if (queued && _serial->isConnected()) {
    uint8_t frame[1];
    frame[0] = PUSH_CODE_MSG_WAITING; // send push 'tickle'
    _serial->writeFrame(frame, 1);
  }
  if (_listener) _listener->onChannelDataRecv(pkt, channel, data_type, data, data_len);
}

uint8_t MyMesh::onContactRequest(const ContactInfo &contact, uint32_t sender_timestamp, const uint8_t *data,
                                 uint8_t len, uint8_t *reply) {
  if (len == 0) return 0;
  if (data[0] == REQ_TYPE_GET_TELEMETRY_DATA) {
    if (len < 2) return 0;
    uint8_t permissions = 0;
    uint8_t cp = contact.flags >> 1; // LSB used as 'favourite' bit (so only use upper bits)

    if (_prefs.telemetry_mode_base == TELEM_MODE_ALLOW_ALL) {
      permissions = TELEM_PERM_BASE;
    } else if (_prefs.telemetry_mode_base == TELEM_MODE_ALLOW_FLAGS) {
      permissions = cp & TELEM_PERM_BASE;
    }

    if (_prefs.telemetry_mode_loc == TELEM_MODE_ALLOW_ALL) {
      permissions |= TELEM_PERM_LOCATION;
    } else if (_prefs.telemetry_mode_loc == TELEM_MODE_ALLOW_FLAGS) {
      permissions |= cp & TELEM_PERM_LOCATION;
    }

    if (_prefs.telemetry_mode_env == TELEM_MODE_ALLOW_ALL) {
      permissions |= TELEM_PERM_ENVIRONMENT;
    } else if (_prefs.telemetry_mode_env == TELEM_MODE_ALLOW_FLAGS) {
      permissions |= cp & TELEM_PERM_ENVIRONMENT;
    }

    uint8_t perm_mask = ~(data[1]);    // NEW: first reserved byte (of 4), is now inverse mask to apply to permissions
    permissions &= perm_mask;

    if (permissions & TELEM_PERM_BASE) { // only respond if base permission bit is set
      telemetry.reset();
      telemetry.addVoltage(TELEM_CHANNEL_SELF, (float)board.getBattMilliVolts() / 1000.0f);
      // query other sensors -- target specific
      sensors.querySensors(permissions, telemetry);

      float temperature = board.getMCUTemperature();
      if(!isnan(temperature)) { // Supported boards with built-in temperature sensor. ESP32-C3 may return NAN
        telemetry.addTemperature(TELEM_CHANNEL_SELF, temperature); // Built-in MCU Temperature
      }

      memcpy(reply, &sender_timestamp,
             4); // reflect sender_timestamp back in response packet (kind of like a 'tag')

      uint8_t tlen = telemetry.getSize();
      memcpy(&reply[4], telemetry.getBuffer(), tlen);
      return 4 + tlen;
    }
  } else if (_listener) {
    return _listener->onUnhandledRequest(contact, sender_timestamp, data, len, reply);
  }
  return 0;
}

void MyMesh::onContactResponse(const ContactInfo &contact, const uint8_t *data, uint8_t len) {
  if (len < 4 || len > MAX_PACKET_PAYLOAD) return;
  uint32_t tag;
  memcpy(&tag, data, 4);

  if (pending_login && memcmp(&pending_login, contact.id.pub_key, 4) == 0) { // check for login response
    // Keep the pending request intact when a truncated response cannot be
    // interpreted. The modern response includes byte 12 (firmware version).
    if (len < 5 || (data[4] == RESP_SERVER_LOGIN_OK && len < 13)) return;
    // yes, is response to pending sendLogin()
    pending_login = 0;

    int i = 0;
    if (len >= 6 && memcmp(&data[4], "OK", 2) == 0) { // legacy Repeater login OK response
      out_frame[i++] = PUSH_CODE_LOGIN_SUCCESS;
      out_frame[i++] = 0; // legacy: is_admin = false
      memcpy(&out_frame[i], contact.id.pub_key, 6);
      i += 6;                                     // pub_key_prefix
    } else if (data[4] == RESP_SERVER_LOGIN_OK) { // new login response
      uint16_t keep_alive_secs = ((uint16_t)data[5]) * 16;
      if (keep_alive_secs > 0) {
        startConnection(contact, keep_alive_secs);
      }
      out_frame[i++] = PUSH_CODE_LOGIN_SUCCESS;
      out_frame[i++] = data[6]; // permissions (eg. is_admin)
      memcpy(&out_frame[i], contact.id.pub_key, 6);
      i += 6; // pub_key_prefix
      memcpy(&out_frame[i], &tag, 4);
      i += 4; // NEW: include server timestamp
      out_frame[i++] = data[7]; // NEW (v7): ACL permissions
      out_frame[i++] = data[12]; // FIRMWARE_VER_LEVEL
    } else {
      out_frame[i++] = PUSH_CODE_LOGIN_FAIL;
      out_frame[i++] = 0; // reserved
      memcpy(&out_frame[i], contact.id.pub_key, 6);
      i += 6; // pub_key_prefix
    }
    _serial->writeFrame(out_frame, i);
  } else if (len > 4 && pending_status.take(contact.id.pub_key, tag)) {
    int i = 0;
    out_frame[i++] = PUSH_CODE_STATUS_RESPONSE;
    out_frame[i++] = 0; // reserved
    memcpy(&out_frame[i], contact.id.pub_key, 6);
    i += 6; // pub_key_prefix
    memcpy(&out_frame[i], &data[4], len - 4);
    i += (len - 4);
    _serial->writeFrame(out_frame, i);
  } else if (len > 4 && pending_telemetry.take(contact.id.pub_key, tag)) {
    int i = 0;
    out_frame[i++] = PUSH_CODE_TELEMETRY_RESPONSE;
    out_frame[i++] = 0; // reserved
    memcpy(&out_frame[i], contact.id.pub_key, 6);
    i += 6; // pub_key_prefix
    memcpy(&out_frame[i], &data[4], len - 4);
    i += (len - 4);
    _serial->writeFrame(out_frame, i);
  } else if (len > 4 && pending_req.take(contact.id.pub_key, tag)) {
    int i = 0;
    out_frame[i++] = PUSH_CODE_BINARY_RESPONSE;
    out_frame[i++] = 0; // reserved
    memcpy(&out_frame[i], &tag, 4);   // app needs to match this to RESP_CODE_SENT.tag
    i += 4;
    memcpy(&out_frame[i], &data[4], len - 4);
    i += (len - 4);
    _serial->writeFrame(out_frame, i);
  } else {
    const bool handled = _listener && len > 4 &&
        _listener->onUnhandledResponse(contact, tag, data + 4, len - 4);
    if (!handled && static_cast<size_t>(len) + 2 <= MAX_FRAME_SIZE) {
      out_frame[0] = PUSH_CODE_BINARY_RESPONSE;
      out_frame[1] = 0;
      memcpy(out_frame + 2, data, len);
      _serial->writeFrame(out_frame, static_cast<size_t>(len) + 2);
    }
  }
}

bool MyMesh::onContactPathRecv(ContactInfo& contact, uint8_t* in_path, uint8_t in_path_len, uint8_t* out_path, uint8_t out_path_len, uint8_t extra_type, uint8_t* extra, uint8_t extra_len) {
  if (extra_type == PAYLOAD_TYPE_RESPONSE && extra_len > 4) {
    uint32_t tag;
    memcpy(&tag, extra, 4);

    if (pending_discovery.take(contact.id.pub_key, tag)) {
      if (!mesh::Packet::isValidPathLen(in_path_len) || !mesh::Packet::isValidPathLen(out_path_len)) {
        MESH_DEBUG_PRINTLN("onContactPathRecv, invalid path sizes: %d, %d", in_path_len, out_path_len);
      } else {
        int i = 0;
        out_frame[i++] = PUSH_CODE_PATH_DISCOVERY_RESPONSE;
        out_frame[i++] = 0; // reserved
        memcpy(&out_frame[i], contact.id.pub_key, 6);
        i += 6; // pub_key_prefix
        out_frame[i++] = out_path_len;
        i += mesh::Packet::writePath(&out_frame[i], out_path, out_path_len);
        out_frame[i++] = in_path_len;
        i += mesh::Packet::writePath(&out_frame[i], in_path, in_path_len);
        // NOTE: telemetry data in 'extra' is discarded at present

        _serial->writeFrame(out_frame, i);
      }
      return false;  // DON'T send reciprocal path!
    }
  }
  // let base class handle received path and data
  return BaseChatMesh::onContactPathRecv(contact, in_path, in_path_len, out_path, out_path_len, extra_type, extra, extra_len);
}

void MyMesh::onControlDataRecv(mesh::Packet *packet) {
  if (packet->payload_len + 4 > sizeof(out_frame)) {
    MESH_DEBUG_PRINTLN("onControlDataRecv(), payload_len too long: %d", packet->payload_len);
    return;
  }
  int i = 0;
  out_frame[i++] = PUSH_CODE_CONTROL_DATA;
  out_frame[i++] = (int8_t)(_radio->getLastSNR() * 4);
  out_frame[i++] = (int8_t)(_radio->getLastRSSI());
  out_frame[i++] = packet->path_len;
  memcpy(&out_frame[i], packet->payload, packet->payload_len);
  i += packet->payload_len;

  if (_serial->isConnected()) {
    _serial->writeFrame(out_frame, i);
  } else {
    MESH_DEBUG_PRINTLN("onControlDataRecv(), data received while app offline");
  }
  if (_listener) _listener->onControlDataRecv(packet);
}

void MyMesh::onRawDataRecv(mesh::Packet *packet) {
  if (packet->payload_len + 4 > sizeof(out_frame)) {
    MESH_DEBUG_PRINTLN("onRawDataRecv(), payload_len too long: %d", packet->payload_len);
    return;
  }
  int i = 0;
  out_frame[i++] = PUSH_CODE_RAW_DATA;
  out_frame[i++] = (int8_t)(_radio->getLastSNR() * 4);
  out_frame[i++] = (int8_t)(_radio->getLastRSSI());
  out_frame[i++] = 0xFF; // reserved (possibly path_len in future)
  memcpy(&out_frame[i], packet->payload, packet->payload_len);
  i += packet->payload_len;

  if (_serial->isConnected()) {
    _serial->writeFrame(out_frame, i);
  } else {
    MESH_DEBUG_PRINTLN("onRawDataRecv(), data received while app offline");
  }
  if (_listener) _listener->onRawDataRecv(packet);
}

void MyMesh::onTraceRecv(mesh::Packet *packet, uint32_t tag, uint32_t auth_code, uint8_t flags,
                         const uint8_t *path_snrs, const uint8_t *path_hashes, uint8_t path_len) {
  uint8_t path_sz = flags & 0x03;  // NEW v1.11+
  if (12 + path_len + (path_len >> path_sz) + 1 > sizeof(out_frame)) {
    MESH_DEBUG_PRINTLN("onTraceRecv(), path_len is too long: %d", (uint32_t)path_len);
    return;
  }
  int i = 0;
  out_frame[i++] = PUSH_CODE_TRACE_DATA;
  out_frame[i++] = 0; // reserved
  out_frame[i++] = path_len;
  out_frame[i++] = flags;
  memcpy(&out_frame[i], &tag, 4);
  i += 4;
  memcpy(&out_frame[i], &auth_code, 4);
  i += 4;
  memcpy(&out_frame[i], path_hashes, path_len);
  i += path_len;

  memcpy(&out_frame[i], path_snrs, path_len >> path_sz);
  i += path_len >> path_sz;
  out_frame[i++] = (int8_t)(packet->getSNR() * 4); // extra/final SNR (to this node)

  if (_serial->isConnected()) {
    _serial->writeFrame(out_frame, i);
  } else {
    MESH_DEBUG_PRINTLN("onTraceRecv(), data received while app offline");
  }
  if (_listener) _listener->onTraceRecv(packet, tag, auth_code, flags, path_snrs, path_hashes, path_len);
}

uint32_t MyMesh::calcFloodTimeoutMillisFor(uint32_t pkt_airtime_millis) const {
  return SEND_TIMEOUT_BASE_MILLIS + (FLOOD_SEND_TIMEOUT_FACTOR * pkt_airtime_millis);
}
uint32_t MyMesh::calcDirectTimeoutMillisFor(uint32_t pkt_airtime_millis, uint8_t path_len) const {
  uint8_t path_hash_count = path_len & 63;
  return SEND_TIMEOUT_BASE_MILLIS +
         ((pkt_airtime_millis * DIRECT_SEND_PERHOP_FACTOR + DIRECT_SEND_PERHOP_EXTRA_MILLIS) *
          (path_hash_count + 1));
}

void MyMesh::onSendTimeout() {}

MyMesh::MyMesh(mesh::Radio &radio, mesh::RNG &rng, mesh::RTCClock &rtc, SimpleMeshTables &tables, DataStore& store, AbstractUITask* ui)
    : BaseChatMesh(radio, *new ArduinoMillis(), rng, rtc, *new StaticPoolPacketManager(16), tables),
      _serial(NULL), telemetry(MAX_PACKET_PAYLOAD - 4), _store(&store), _ui(ui), _iter(0) {
  _iter_started = false;
  _cli_rescue = false;
  cli_command[0] = 0;
  offline_queue_len = 0;
  app_target_ver = 0;
  clearPendingReqs();
  sign_data = NULL;
  dirty_contacts.clear();
  storage_recovery_required = false;
  storage_recovery_error_pending = false;
  next_ui_message_generation = 0;
  memset(advert_paths, 0, sizeof(advert_paths));
  memset(network_status, 0, sizeof(network_status));
  memset(recent_chat, 0, sizeof(recent_chat));
  memset(&link_test, 0, sizeof(link_test));
  link_test.best_snr_q4 = -128;
  link_test.worst_snr_q4 = 127;
  last_rx_snr_q4 = 0;
  last_rx_rssi = 0;
  recent_chat_head = 0;
  channel_busy_ms = 0;
  channel_busy_sample_ms = millis();
  next_auto_advert = 0;
  phone_gps_last_update_ms = 0;
  memset(send_scope.key, 0, sizeof(send_scope.key));
  send_unscoped = false;

  // defaults
  _prefs.airtime_factor = 1.0;
  _prefs.tx_delay_factor = 0.5f;
  _prefs.direct_tx_delay_factor = 0.2f;
  strcpy(_prefs.node_name, "NONAME");
  _prefs.freq = LORA_FREQ;
  _prefs.sf = LORA_SF;
  _prefs.bw = LORA_BW;
  _prefs.cr = LORA_CR;
  _prefs.tx_power_dbm = LORA_TX_POWER;
  _prefs.gps_enabled = 0;       // GPS disabled by default
  _prefs.gps_interval = 0;      // No automatic GPS updates by default
  _prefs.adc_multiplier = 0.0f;
  _prefs.notify_mode = DEFAULT_NOTIFY_MODE & NOTIFY_MODE_ALL;
  _prefs.notify_gpio_pin = DEFAULT_NOTIFY_GPIO_PIN;
  _prefs.notify_tone_pin = DEFAULT_NOTIFY_TONE_PIN;
  _prefs.notify_vibe_pin = DEFAULT_NOTIFY_VIBE_PIN;
  _prefs.notify_tone_id = DEFAULT_NOTIFY_TONE_ID;
  _prefs.notify_tone_volume = DEFAULT_NOTIFY_TONE_VOLUME;
  _prefs.auto_advert_interval_mins = 0;
  _prefs.ch2_mode = CH2_MODE_OFF;
  _prefs.board_leds_enabled = BOARD_LEDS_DEFAULT ? 1 : 0;
#if defined(UI_T096_PREMIUM_TFT)
  _prefs.ui_font = 10;
#else
  _prefs.ui_font = 5;
#endif
  _prefs.ui_theme = 0;
  _prefs.unread_led_enabled = 1;
  _prefs.msg_popup_enabled = 1;
  _prefs.important_notify_mode = DEFAULT_IMPORTANT_NOTIFY_MODE & NOTIFY_MODE_ALL;
#ifdef UI_FORCE_IMPORTANT_NOTIFY_MODE
  _prefs.important_notify_mode = UI_FORCE_IMPORTANT_NOTIFY_MODE & NOTIFY_MODE_ALL;
#endif
  _prefs.notifications_muted = 0;
  _prefs.ui_top_color = 1;
  _prefs.ui_bottom_color = 0;
  _prefs.backlight_timeout_idx = 0;
  _prefs.offline_dm_led_enabled = 1;
  _prefs.ble_dm_led_enabled = 1;
  _prefs.low_battery_shutdown_enabled = LOW_BATTERY_SHUTDOWN_DEFAULT_ENABLED ? 1 : 0;
  _prefs.notify_tone_bridge_enabled = 0;
  _prefs.notify_tone_8bit_enabled = 0;
  _prefs.notify_pin_fix_version = 0;
#ifdef DEFAULT_NOTIFY_TONE_HIGH_DRIVE
  _prefs.notify_tone_high_drive_enabled = DEFAULT_NOTIFY_TONE_HIGH_DRIVE ? 1 : 0;
#else
  _prefs.notify_tone_high_drive_enabled = 0;
#endif
  _prefs.notify_tone_resonance_hz = DEFAULT_NOTIFY_TONE_RESONANCE_HZ;
  _prefs.notify_tone_dm_id = _prefs.notify_tone_id;
  _prefs.notify_tone_mention_id = _prefs.notify_tone_id;
  _prefs.notify_tone_system_id = _prefs.notify_tone_id;
  _prefs.smart_profile_id = SMART_PROFILE_CUSTOM;
  _prefs.favorite_setting_1 = SMART_FAVORITE_NOTIFY_MODE;
  _prefs.favorite_setting_2 = SMART_FAVORITE_SYSTEM_TONE;
  _prefs.favorite_setting_3 = SMART_FAVORITE_BLUETOOTH;
  _prefs.gps_source = GPS_SOURCE_HW;
  _prefs.timezone_offset_minutes = 360;
  _prefs.radio_fem_rxgain = 1;
  _prefs.radio_fem_txgain = 0;
  //_prefs.rx_delay_base = 10.0f;  enable once new algo fixed
  _prefs.setRepeatEn(false);
#if defined(USE_SX1262) || defined(USE_SX1268)
#ifdef SX126X_RX_BOOSTED_GAIN
  _prefs.rx_boosted_gain = SX126X_RX_BOOSTED_GAIN;
#else
  _prefs.rx_boosted_gain = 1; // enabled by default
#endif
#endif
  _prefs.powersaving_enabled = 1; // Power Saving enabled by default

  // FEM RXPS defaults
  // _prefs.radio_fem_rxps = 1; // Coming soon
}

bool MyMesh::begin(bool has_display) {
  _radio_startup_error = false;
  BaseChatMesh::begin();

  const IdentityLoadStatus identity_status = _store->loadMainIdentityStatus(self_id);
  if (identity_status == IdentityLoadStatus::CORRUPT_OR_IO) {
    MESH_DEBUG_PRINTLN("FATAL: stored identity is corrupt or unreadable; refusing silent replacement");
    return false;
  }
  if (identity_status == IdentityLoadStatus::NOT_FOUND) {
    self_id = radio_new_identity(); // create new random identity
    int count = 0;
    while (count < 10 && (self_id.pub_key[0] == 0x00 || self_id.pub_key[0] == 0xFF)) { // reserved id hashes
      self_id = radio_new_identity();
      count++;
    }
    if (self_id.pub_key[0] == 0x00 || self_id.pub_key[0] == 0xFF ||
        !_store->saveMainIdentity(self_id)) {
      MESH_DEBUG_PRINTLN("FATAL: unable to durably create the first node identity");
      return false;
    }
  }

// if name is provided as a build flag, use that as default node name instead
#ifdef ADVERT_NAME
  strcpy(_prefs.node_name, ADVERT_NAME);
#else
  // use hex of first 4 bytes of identity public key as default node name
  char pub_key_hex[10];
  mesh::Utils::toHex(pub_key_hex, self_id.pub_key, 4);
  strcpy(_prefs.node_name, pub_key_hex);
#endif

  // if build provides default-scope, init with that
#ifdef DEFAULT_FLOOD_SCOPE_NAME
  strcpy(_prefs.default_scope_name, DEFAULT_FLOOD_SCOPE_NAME);
  {
    TransportKeyStore temp;
    TransportKey key;
    temp.getAutoKeyFor(0, "#" DEFAULT_FLOOD_SCOPE_NAME, key);
    memcpy(_prefs.default_scope_key, key.key, sizeof(key.key));
  }
#endif

  // load persisted prefs
  _store->loadPrefs(_prefs);
  sensors.node_lat = _prefs.node_lat;
  sensors.node_lon = _prefs.node_lon;

  // sanitise bad pref values
  _prefs.rx_delay_base = constrain(_prefs.rx_delay_base, 0, 20.0f);
  // The native nRF52 build uses -Ofast; inspect IEEE bits, not isfinite().
  if (!finiteLoRaFloat(_prefs.tx_delay_factor)) _prefs.tx_delay_factor = 0.5f;
  if (!finiteLoRaFloat(_prefs.direct_tx_delay_factor)) _prefs.direct_tx_delay_factor = 0.2f;
  _prefs.tx_delay_factor = constrain(_prefs.tx_delay_factor, 0, 2.0f);
  _prefs.direct_tx_delay_factor = constrain(_prefs.direct_tx_delay_factor, 0, 2.0f);
  _prefs.cad_enabled = constrain(_prefs.cad_enabled, 0, 1);
  _prefs.airtime_factor = constrain(_prefs.airtime_factor, 0, 9.0f);
  _prefs.freq = constrain(_prefs.freq, 150.0f, 2500.0f);
  _prefs.bw = constrain(_prefs.bw, 7.8f, 500.0f);
  _prefs.sf = constrain(_prefs.sf, 5, 12);
  _prefs.cr = constrain(_prefs.cr, 5, 8);
  _prefs.tx_power_dbm = constrain(_prefs.tx_power_dbm, -9, MAX_LORA_TX_POWER);
  _prefs.gps_enabled = constrain(_prefs.gps_enabled, 0, 1);  // Ensure boolean 0 or 1
  _prefs.gps_interval = constrain(_prefs.gps_interval, 0, 86400);  // Max 24 hours
  _prefs.timezone_offset_minutes =
      normalizeTimezoneOffsetMinutes(_prefs.timezone_offset_minutes);

#if UI_PHONE_GPS == 1
  if (_prefs.gps_source != GPS_SOURCE_PHONE) _prefs.gps_source = GPS_SOURCE_HW;
#else
  _prefs.gps_source = GPS_SOURCE_HW;
  phone_gps_last_update_ms = 0;
#endif
  if (!isValidAutoAdvertIntervalMins(_prefs.auto_advert_interval_mins)) {
    _prefs.auto_advert_interval_mins = 0;
  }
  _prefs.ch2_mode = CH2_MODE_OFF; // CH2 transport is not implemented in this release
  _prefs.board_leds_enabled = constrain(_prefs.board_leds_enabled, 0, 1);
  meshcoreSetBoardLedsEnabled(_prefs.board_leds_enabled != 0);
  bool adc_prefs_repaired = false;
  if (!board.setAdcMultiplier(_prefs.adc_multiplier)) {
    _prefs.adc_multiplier = 0.0f;  // board-default sentinel
    board.setAdcMultiplier(0.0f);
    adc_prefs_repaired = true;
  }
  _prefs.low_battery_shutdown_enabled = constrain(_prefs.low_battery_shutdown_enabled, 0, 1);
  _prefs.notify_mode &= NOTIFY_MODE_ALL;
#ifdef PIN_MSG_ALERT
  if (_prefs.notify_gpio_pin < 0) _prefs.notify_gpio_pin = DEFAULT_NOTIFY_GPIO_PIN;
#else
  _prefs.notify_gpio_pin = -1;
#endif
#if defined(UI_OPTIONAL_NOTIFY_TONE) && UI_OPTIONAL_NOTIFY_TONE
  // -1 is an intentional disconnected external output, including after reboot.
  // Keep the existing fixed-pin repair policy on the nRF profiles.
  if (_prefs.notify_tone_pin < -1) _prefs.notify_tone_pin = DEFAULT_NOTIFY_TONE_PIN;
#elif defined(PIN_BUZZER) || defined(PIN_MSG_TONE) || defined(PIN_MSG_ALERT)
  if (_prefs.notify_tone_pin < 0) _prefs.notify_tone_pin = DEFAULT_NOTIFY_TONE_PIN;
#else
  _prefs.notify_tone_pin = -1;
#endif
  if (_prefs.notify_vibe_pin < -1) _prefs.notify_vibe_pin = DEFAULT_NOTIFY_VIBE_PIN;
  if (_prefs.notify_tone_id >= NOTIFY_TONE_COUNT) _prefs.notify_tone_id = DEFAULT_NOTIFY_TONE_ID;
  if (_prefs.notify_tone_volume == 0 || _prefs.notify_tone_volume > 10) {
    _prefs.notify_tone_volume = DEFAULT_NOTIFY_TONE_VOLUME;
  }
#if DEFAULT_NOTIFY_REPAIR_LEGACY
  bool notify_prefs_changed = false;
#ifdef PIN_MSG_ALERT
  // Early SmartUI builds stored the shared alert LED as the tone GPIO.  The
  // value is syntactically valid, so the normal range checks cannot repair it.
  notify_prefs_changed = migrateLegacyNotifyPins(
      _prefs, PIN_MSG_ALERT, DEFAULT_NOTIFY_GPIO_PIN, DEFAULT_NOTIFY_TONE_PIN,
      DEFAULT_NOTIFY_REPAIR_LEGACY);
#else
  if (_prefs.notify_pin_fix_version < DEFAULT_NOTIFY_REPAIR_LEGACY) {
    _prefs.notify_pin_fix_version = DEFAULT_NOTIFY_REPAIR_LEGACY;
    notify_prefs_changed = true;
  }
#endif

#endif
#if defined(UI_T096_PREMIUM_TFT)
  if (_prefs.ui_font < 5 || _prefs.ui_font > UI_FONT_PREF_MAX) _prefs.ui_font = 10;
#else
  _prefs.ui_font = constrain(_prefs.ui_font, 0, UI_FONT_PREF_MAX);
#endif
  _prefs.ui_theme = constrain(_prefs.ui_theme, 0, 6);
  _prefs.unread_led_enabled = constrain(_prefs.unread_led_enabled, 0, 1);
  _prefs.msg_popup_enabled = constrain(_prefs.msg_popup_enabled, 0, 1);
  // Unknown/corrupt values must not opt a user into radio maintenance.
  if (_prefs.agc_reset_enabled != 1) _prefs.agc_reset_enabled = 0;
  _prefs.notifications_muted = constrain(_prefs.notifications_muted, 0, 1);
  _prefs.night_quiet_active = constrain(_prefs.night_quiet_active, 0, 1);
  if (_prefs.night_prompt_day > 100000UL) _prefs.night_prompt_day = 0;
  _prefs.ui_top_color = constrain(_prefs.ui_top_color, 0, 5);
  _prefs.ui_bottom_color = constrain(_prefs.ui_bottom_color, 0, 5);
  _prefs.backlight_timeout_idx = constrain(_prefs.backlight_timeout_idx, 0, 2);
  _prefs.offline_dm_led_enabled = constrain(_prefs.offline_dm_led_enabled, 0, 1);
  _prefs.ble_dm_led_enabled = constrain(_prefs.ble_dm_led_enabled, 0, 1);
  _prefs.notify_tone_bridge_enabled = constrain(_prefs.notify_tone_bridge_enabled, 0, 1);
  _prefs.notify_tone_8bit_enabled = constrain(_prefs.notify_tone_8bit_enabled, 0, 1);
  _prefs.notify_tone_high_drive_enabled = constrain(_prefs.notify_tone_high_drive_enabled, 0, 1);
  if (_prefs.notify_tone_resonance_hz < 1800 || _prefs.notify_tone_resonance_hz > 4200) {
    _prefs.notify_tone_resonance_hz = DEFAULT_NOTIFY_TONE_RESONANCE_HZ;
  }
  if (_prefs.notify_tone_dm_id >= NOTIFY_TONE_COUNT) _prefs.notify_tone_dm_id = _prefs.notify_tone_id;
  if (_prefs.notify_tone_mention_id >= NOTIFY_TONE_COUNT) _prefs.notify_tone_mention_id = _prefs.notify_tone_id;
  if (_prefs.notify_tone_system_id >= NOTIFY_TONE_COUNT) _prefs.notify_tone_system_id = _prefs.notify_tone_id;
#if defined(UI_SMART_B12_TONE_LIST) && UI_SMART_B12_TONE_LIST == 1
  _prefs.notify_tone_id = _prefs.notify_tone_system_id;
  _prefs.notify_tone_dm_id = _prefs.notify_tone_system_id;
  _prefs.notify_tone_mention_id = _prefs.notify_tone_system_id;
#endif
  if (_prefs.smart_profile_id > SMART_PROFILE_NIGHT) _prefs.smart_profile_id = SMART_PROFILE_CUSTOM;
  if (_prefs.favorite_setting_1 == 0 || _prefs.favorite_setting_1 > SMART_FAVORITE_MAX) {
    _prefs.favorite_setting_1 = SMART_FAVORITE_NOTIFY_MODE;
  }
  if (_prefs.favorite_setting_2 == 0 || _prefs.favorite_setting_2 > SMART_FAVORITE_MAX) {
    _prefs.favorite_setting_2 = SMART_FAVORITE_SYSTEM_TONE;
  }
  if (_prefs.favorite_setting_3 == 0 || _prefs.favorite_setting_3 > SMART_FAVORITE_MAX) {
    _prefs.favorite_setting_3 = SMART_FAVORITE_BLUETOOTH;
  }
#if !defined(UI_TONE_8BIT_PAGE) || UI_TONE_8BIT_PAGE != 1
  _prefs.notify_tone_8bit_enabled = 0;
#endif
#if !defined(UI_TONE_BRIDGE_PAGE) || UI_TONE_BRIDGE_PAGE != 1
  _prefs.notify_tone_bridge_enabled = 0;
#elif defined(DEFAULT_NOTIFY_TONE_PIN)
  if (_prefs.notify_tone_bridge_enabled) _prefs.notify_tone_pin = DEFAULT_NOTIFY_TONE_PIN;
#endif
#if !defined(UI_TONE_HIGH_DRIVE_PAGE) || UI_TONE_HIGH_DRIVE_PAGE != 1
  _prefs.notify_tone_high_drive_enabled = 0;
#endif
  _prefs.important_notify_mode &= NOTIFY_MODE_ALL;

  // Persist one-time repairs immediately.  ADC repair is independent of the
  // optional legacy notification-pin migration and must run on every board.
  bool startup_prefs_repaired = adc_prefs_repaired;
#if DEFAULT_NOTIFY_REPAIR_LEGACY
  startup_prefs_repaired = startup_prefs_repaired || notify_prefs_changed;
#endif
  if (startup_prefs_repaired && !_store->savePrefs(_prefs)) {
    MESH_DEBUG_PRINTLN("ERROR: unable to persist repaired startup preferences");
  }

#ifdef BLE_PIN_CODE // 123456 by default
  if (_prefs.ble_pin == 0) {
#ifdef DISPLAY_CLASS
    if (has_display && BLE_PIN_CODE == 123456) {
      StdRNG rng;
      _active_ble_pin = rng.nextInt(100000, 999999);
#if defined(BLE_PIN_PERSIST_RANDOM) && BLE_PIN_PERSIST_RANDOM
      // Generate a new passkey after an erase/factory reset, then keep it
      // stable across ordinary reboots so the printed UI value stays useful.
      _prefs.ble_pin = _active_ble_pin;
      if (!_store->savePrefs(_prefs)) {
        // A random but non-durable PIN would change on every reboot and make
        // the UI misleading.  Fall back to the documented static board PIN.
        _prefs.ble_pin = 0;
        _active_ble_pin = BLE_PIN_CODE;
        MESH_DEBUG_PRINTLN("ERROR: unable to persist random BLE PIN; using static fallback");
      }
#endif
    } else {
      _active_ble_pin = BLE_PIN_CODE; // otherwise static pin
    }
#else
    _active_ble_pin = BLE_PIN_CODE; // otherwise static pin
#endif
  } else {
    _active_ble_pin = _prefs.ble_pin;
  }
#else
  _active_ble_pin = 0;
#endif

  resetContacts();
  _store->loadContacts(this);
  bootstrapRTCfromContacts();
  addChannel("Public", PUBLIC_GROUP_PSK); // pre-configure Andy's public channel
  _store->loadChannels(this);

  if (!setCompanionRadioParamsChecked(_prefs.freq, _prefs.bw, _prefs.sf, _prefs.cr)) {
    // Older firmware could persist a bandwidth/frequency the radio rejected.
    // Recover using the board's known boot profile, never stale RXPS geometry.
    if (!setCompanionRadioParamsChecked(LORA_FREQ, LORA_BW, LORA_SF, LORA_CR)) {
      MESH_DEBUG_PRINTLN("ERROR: unable to apply a safe radio configuration");
      _radio_startup_error = true;
      return false;
    }
    _prefs.freq = LORA_FREQ;
    _prefs.bw = LORA_BW;
    _prefs.sf = LORA_SF;
    _prefs.cr = LORA_CR;
    _prefs.setRepeatEn(false);
    if (!_store->savePrefs(_prefs)) {
      MESH_DEBUG_PRINTLN("ERROR: safe radio fallback active but not persisted");
    }
  }
  radio_driver.setTxPower(_prefs.tx_power_dbm);
  radio_driver.setRxBoostedGainMode(_prefs.rx_boosted_gain);
  board.setLoRaFemLnaEnabled(_prefs.radio_fem_rxgain);
  board.setLoRaFemPaGainEnabled(_prefs.radio_fem_txgain);
  MESH_DEBUG_PRINTLN("RX Boosted Gain Mode: %s",
                     radio_driver.getRxBoostedGainMode() ? "Enabled" : "Disabled");
  applyCompanionRxPowerSaving(_prefs.sf, _prefs.bw);
  updateAutoAdvertTimer();
  return true;
}

const char *MyMesh::getNodeName() {
  return _prefs.node_name;
}
NodePrefs *MyMesh::getNodePrefs() {
  return &_prefs;
}
uint32_t MyMesh::getBLEPin() {
  return _active_ble_pin;
}

uint16_t MyMesh::getAutoAdvertIntervalMins() const {
  return _prefs.auto_advert_interval_mins;
}

#if SMARTUI_CONNECTION_SELECTOR
bool MyMesh::validateLocalRadioSettings(float freq, float bw, uint8_t sf, uint8_t cr) const {
  return validateCompanionRadioParams(freq, bw, sf, cr);
}

bool MyMesh::applyLocalRadioSettings(float freq, float bw, uint8_t sf, uint8_t cr) {
  if (!setCompanionRadioParamsChecked(freq, bw, sf, cr)) return false;
  applyCompanionRxPowerSaving(sf, bw);
  return true;
}

bool MyMesh::localRadioSettingsHealthy() const {
#ifdef WRAPPER_CLASS
  return radio_driver.isConfigValid() && !_radio_startup_error;
#else
  return !_radio_startup_error;
#endif
}

bool MyMesh::localRadioSettingsBusy() {
  return hasPendingWork() || radio_driver.isReceiving() || !radio_driver.isInRecvMode();
}

// The setters below mirror CMD_SET_ADVERT_NAME, CMD_SET_DEVICE_PIN,
// CMD_SET_RADIO_TX_POWER, CMD_SET_TUNING_PARAMS, CMD_SET_OTHER_PARAMS
// (multi-acks), CMD_SET_PATH_HASH_MODE and CMD_REBOOT.
bool MyMesh::setLocalNodeName(const char* name) {
  if (!name) return false;
  const size_t length = strlen(name);
  if (length == 0 || length >= sizeof(_prefs.node_name)) return false;
  // Saving a name must not retune the radio or reapply unrelated UI state on
  // failure. Keep only the fields touched here and by savePrefs().
  char before[sizeof(_prefs.node_name)];
  memcpy(before, _prefs.node_name, sizeof(before));
  const double before_lat = _prefs.node_lat;
  const double before_lon = _prefs.node_lon;
  memcpy(_prefs.node_name, name, length + 1);
  if (savePrefs()) return true;
  memcpy(_prefs.node_name, before, sizeof(before));
  _prefs.node_lat = before_lat;
  _prefs.node_lon = before_lon;
  return false;
}

bool MyMesh::setLocalBlePin(uint32_t pin) {
  if (!(pin == 0 || (pin >= 100000 && pin <= 999999))) return false;
  const NodePrefs before = _prefs;
  _prefs.ble_pin = pin;
  return commitPrefsOrRollback(before);
}

bool MyMesh::setLocalTxPower(int8_t dbm) {
  if (dbm < -9 || dbm > MAX_LORA_TX_POWER) return false;
  const int8_t old_power = _prefs.tx_power_dbm;
  const double before_lat = _prefs.node_lat;
  const double before_lon = _prefs.node_lon;
  _prefs.tx_power_dbm = dbm;
  if (!savePrefs()) {
    _prefs.tx_power_dbm = old_power;
    _prefs.node_lat = before_lat;
    _prefs.node_lon = before_lon;
    return false;
  }
  radio_driver.setTxPower(_prefs.tx_power_dbm);
  return true;
}

bool MyMesh::setLocalTuning(float rx_delay, float airtime_factor) {
  const NodePrefs before = _prefs;
  _prefs.rx_delay_base = rx_delay;
  _prefs.airtime_factor = airtime_factor;
  return commitPrefsOrRollback(before);
}

bool MyMesh::setLocalMultiAcks(uint8_t count) {
  const NodePrefs before = _prefs;
  _prefs.multi_acks = count;
  return commitPrefsOrRollback(before);
}

bool MyMesh::setLocalPathHashMode(uint8_t mode) {
  if (mode >= 3) return false;
  const NodePrefs before = _prefs;
  _prefs.path_hash_mode = mode;
  return commitPrefsOrRollback(before);
}

bool MyMesh::setLocalRxBoostedGain(bool boosted, bool& supported) {
  supported = radio_driver.setRxBoostedGainMode(boosted);
  if (!supported) {
    radio_driver.setRxBoostedGainMode(_prefs.rx_boosted_gain != 0);
    return false;
  }
  const NodePrefs before = _prefs;
  _prefs.rx_boosted_gain = boosted ? 1 : 0;
  return commitPrefsOrRollback(before);  // A failed save re-applies the old gain.
}

bool MyMesh::setLocalTimezoneMinutes(int16_t minutes) {
  if (normalizeTimezoneOffsetMinutes(minutes) != minutes) return false;
  const NodePrefs before = _prefs;
  _prefs.timezone_offset_minutes = minutes;
  return commitPrefsOrRollback(before);
}

void MyMesh::rebootLocal() {
  if (!flushPendingStorage()) return;
  board.reboot();
}
#endif

void MyMesh::updateAutoAdvertTimer() {
  if (_prefs.auto_advert_interval_mins > 0) {
    next_auto_advert = futureMillis((uint32_t)_prefs.auto_advert_interval_mins * 60UL * 1000UL);
  } else {
    next_auto_advert = 0;
  }
}

bool MyMesh::cycleAutoAdvertInterval() {
  const NodePrefs before = _prefs;
  _prefs.auto_advert_interval_mins = nextAutoAdvertIntervalMins(_prefs.auto_advert_interval_mins);
  if (!commitPrefsOrRollback(before)) return false;
  updateAutoAdvertTimer();
  return true;
}

void MyMesh::applyUiPrefsRuntime() {
  board.setLoRaFemLnaEnabled(_prefs.radio_fem_rxgain != 0);
  board.setLoRaFemPaGainEnabled(_prefs.radio_fem_txgain != 0);
  radio_driver.setRxBoostedGainMode(_prefs.rx_boosted_gain != 0);
  meshcoreSetBoardLedsEnabled(_prefs.board_leds_enabled != 0);
  board.setAdcMultiplier(_prefs.adc_multiplier);
  updateAutoAdvertTimer();
#if ENV_INCLUDE_GPS == 1
  applyGpsPrefs();
#endif
}

bool MyMesh::commitPrefsOrRollback(const NodePrefs& before) {
  return mesh::storage::persistOrRollback(
      _prefs, before,
      [this]() { return savePrefs(); },
      [this]() { applyUiPrefsRuntime(); });
}

bool MyMesh::flushPendingStorage() {
  return mesh::storage::flushDeferredSave(
      dirty_contacts, storage_recovery_required,
      [this]() { return saveContacts(); });
}

bool MyMesh::isPhoneGpsFresh() const {
  return isPhoneGpsEnabled() && phone_gps_last_update_ms != 0 &&
         (unsigned long)(millis() - phone_gps_last_update_ms) <= PHONE_GPS_STALE_MS;
}

uint32_t MyMesh::getPhoneGpsAgeSeconds() const {
  if (phone_gps_last_update_ms == 0) return 0xFFFFFFFFUL;
  return (uint32_t)((unsigned long)(millis() - phone_gps_last_update_ms) / 1000UL);
}

const char* MyMesh::getGpsSourceName() const {
  return isPhoneGpsEnabled() ? "PHONE" : "HW";
}

bool MyMesh::setGpsSource(uint8_t source, bool save) {
#if UI_PHONE_GPS == 1
  source = source == GPS_SOURCE_PHONE ? GPS_SOURCE_PHONE : GPS_SOURCE_HW;
#else
  source = GPS_SOURCE_HW;
#endif
  if (_prefs.gps_source == source) return true;
  const NodePrefs before = _prefs;
  const uint32_t previous_phone_gps_update = phone_gps_last_update_ms;
  _prefs.gps_source = source;
  phone_gps_last_update_ms = 0;
#if ENV_INCLUDE_GPS == 1
  if (source == GPS_SOURCE_PHONE) {
    sensors.setSettingValue("gps", "0");
    _prefs.gps_enabled = 0;
  }
#endif
  if (save && !commitPrefsOrRollback(before)) {
    phone_gps_last_update_ms = previous_phone_gps_update;
#if ENV_INCLUDE_GPS == 1
    applyGpsPrefs();
#endif
    return false;
  }
  return true;
}

bool MyMesh::setPhoneGpsFix(int32_t lat, int32_t lon, int32_t alt) {
#if UI_PHONE_GPS != 1
  (void)lat;
  (void)lon;
  (void)alt;
  return false;
#else
  if (lat < -90000000L || lat > 90000000L || lon < -180000000L || lon > 180000000L) {
    return false;
  }
  if (!isPhoneGpsEnabled() && !setGpsSource(GPS_SOURCE_PHONE, true)) return false;
  sensors.node_lat = ((double)lat) / 1000000.0;
  sensors.node_lon = ((double)lon) / 1000000.0;
  sensors.node_altitude = ((double)alt) / 1000.0;
  phone_gps_last_update_ms = millis();
  if (phone_gps_last_update_ms == 0) phone_gps_last_update_ms = 1;
  return true;
#endif
}

bool MyMesh::getShareableLocation(double& lat, double& lon, double& alt) const {
  if (isPhoneGpsEnabled() && !isPhoneGpsFresh()) return false;
  lat = sensors.node_lat;
  lon = sensors.node_lon;
  alt = sensors.node_altitude;
  return lat >= -90.0 && lat <= 90.0 && lon >= -180.0 && lon <= 180.0;
}

struct FreqRange {
  uint32_t lower_freq, upper_freq;
};

static FreqRange repeat_freq_ranges[] = {
  #ifdef ALLOWED_REPEAT_FREQ_RANGE
  ALLOWED_REPEAT_FREQ_RANGE
  #else
  { 433000, 433000 },
  { 869495, 869495 },
  { 918000, 918000 }
  #endif
};

bool MyMesh::isValidClientRepeatFreq(uint32_t f) const {
  for (int i = 0; i < sizeof(repeat_freq_ranges)/sizeof(repeat_freq_ranges[0]); i++) {
    auto r = &repeat_freq_ranges[i];
    if (f >= r->lower_freq && f <= r->upper_freq) return true;
  }
  return false;
}

void MyMesh::startInterface(BaseSerialInterface &serial) {
  _serial = &serial;
  serial.enable();
#if SMARTUI_CONNECTION_SELECTOR
  last_local_session_generation = serial.sessionGeneration();
#endif
}

#if SMARTUI_CONNECTION_SELECTOR
bool MyMesh::setRemoteCliPermission(const uint8_t pub_key[PUB_KEY_SIZE], bool enabled) {
  if (!pub_key) return false;
  ContactInfo* contact = lookupContactByPubKey(pub_key, PUB_KEY_SIZE);
  if (!contact) return false;
  if (contact->isRemoteCLIAllowed() == enabled) return true;
  const ContactInfo previous = *contact;
  if (enabled) contact->flags |= 0x10;
  else contact->flags &= ~0x10;
  contact->lastmod = getRTCClock()->getCurrentTime();
  if (saveContacts()) return true;
  *contact = previous;
  return false;
}

bool MyMesh::executeLocalCli(void* context, const char* command, char* reply, size_t capacity) {
  MyMesh& self = *static_cast<MyMesh*>(context);
  int written;
  if (strcmp(command, "board") == 0) {
    written = snprintf(reply, capacity, "%s", board.getManufacturerName());
  } else if (strcmp(command, "ver") == 0) {
    written = snprintf(reply, capacity, "SmartUI %s; firmware=%s", SMARTUI_VERSION, FIRMWARE_VERSION);
  } else if (strcmp(command, "get name") == 0) {
    written = snprintf(reply, capacity, "> %.31s", self._prefs.node_name);
  } else if (strcmp(command, "get pin") == 0 || strcmp(command, "get ble.pin") == 0) {
#if defined(BLE_PIN_CODE) && !defined(SMARTUI_DISABLE_BLE)
    const uint32_t pin = self.getBLEPin();
    written = pin ? snprintf(reply, capacity, "> %06lu", static_cast<unsigned long>(pin))
                  : snprintf(reply, capacity, "> 0");
#else
    written = snprintf(reply, capacity, "Error: unsupported");
#endif
  } else if (strcmp(command, "get radio") == 0) {
    written = snprintf(reply, capacity, "> %.3f,%.3f,%u,%u",
        static_cast<double>(self._prefs.freq), static_cast<double>(self._prefs.bw),
        static_cast<unsigned>(self._prefs.sf), static_cast<unsigned>(self._prefs.cr));
  } else if (strcmp(command, "ui") == 0 || strncmp(command, "ui ", 3) == 0) {
    return executeSmartUiCliCommand(command, reply, capacity);
  } else {
    // Upstream companion commands only: no rescue/raw CLI, filesystem, or
    // remote-command fallback.
    return executeMeshCoreCliCommand(command, reply, capacity);
  }
  if (written < 0 || static_cast<size_t>(written) >= capacity)
    snprintf(reply, capacity, "Error: response too long");
  return true;
}

void MyMesh::handleLocalCliFrame(size_t length) {
  bool arm_mode = false;
  const size_t reply_length = _local_cli.handle(cmd_frame, length, out_frame,
      sizeof(out_frame), executeLocalCli, this, arm_mode);
  if (reply_length && _serial) {
    const size_t queued = _serial->writeFrame(out_frame, reply_length);
    // Only this exact successful mode response can arm a deferred switch.
    // Prefix correlation is not an acknowledgement or a replay cache.
    if (arm_mode && queued == reply_length) connection_controller.apiReplyQueued();
  }
}

void MyMesh::resetLocalAppSession() {
  _local_cli.resetSession();
  resetSmartUiCliSession();
  last_local_session_generation = _serial ? _serial->sessionGeneration() : 0;
  _iter_started = false;
  _iter_start_pending = false;
  _iter_filter_since = 0;
  _iter_start_time = 0;
  _iter_remaining = 0;
  _most_recent_lastmod = 0;
  app_target_ver = 0;
  clearPendingReqs();
  if (sign_data) {
    // Do not leave the previous client's unfinished signing payload in RAM.
    volatile uint8_t* p = sign_data;
    for (uint32_t i = 0; i < sign_data_len; ++i) p[i] = 0;
    free(sign_data);
    sign_data = nullptr;
  }
  sign_data_len = 0;
  memset(out_frame, 0, sizeof(out_frame));
  memset(send_scope.key, 0, sizeof(send_scope.key));
  send_unscoped = false;
  if (_ui) _ui->setHasConnection(false);
  // cmd_frame may already contain the FIRST frame of the new session. Never
  // erase it here, and never clear unread messages or the offline queue.
}
#endif

void MyMesh::handleCmdFrame(size_t len) {
  const companion::FrameValidationResult frame_status = companion::validateCommandFrame(
      cmd_frame, len, MAX_FRAME_SIZE, PUB_KEY_SIZE, MAX_PATH_SIZE, MAX_PACKET_PAYLOAD);
  if (frame_status != companion::kFrameValid) {
    MESH_DEBUG_PRINTLN("ERROR: malformed companion frame: status=%d len=%u",
                       (int)frame_status, (unsigned)len);
    if (_serial) writeErrFrame(ERR_CODE_ILLEGAL_ARG);
    return;
  }

  // SmartUI 0.11's fork-local API is archived, not a second active control
  // protocol. Preserve the ordinary unsupported-command response for clients.
  if (cmd_frame[0] == 201) {
    writeErrFrame(ERR_CODE_UNSUPPORTED_CMD);
    return;
  }

#if SMARTUI_CONNECTION_SELECTOR
  if (cmd_frame[0] == smartui::SmartUiCli::COMMAND) {
    handleLocalCliFrame(len);
    return;
  }
#endif

  handleStandardCmdFrame(len);
}

// Keep native command snapshots out of the local CLI call chain. Merely
// returning early above did not help: ARM GCC reserved this handler's 1 KiB
// stack frame before dispatching CMD66, on a 4 KiB nRF52 loop-task stack.
void MyMesh::handleStandardCmdFrame(size_t len) {
  if (cmd_frame[0] == CMD_DEVICE_QUERY && len >= 2) { // sent when app establishes connection
    app_target_ver = cmd_frame[1];                    // which version of protocol does app understand

    int i = 0;
    out_frame[i++] = RESP_CODE_DEVICE_INFO;
    out_frame[i++] = FIRMWARE_VER_CODE;
    out_frame[i++] = MAX_CONTACTS / 2;   // v3+
    out_frame[i++] = MAX_GROUP_CHANNELS; // v3+
    memcpy(&out_frame[i], &_prefs.ble_pin, 4);
    i += 4;
    memset(&out_frame[i], 0, 12);
    strcpy((char *)&out_frame[i], FIRMWARE_BUILD_DATE);
    i += 12;
    StrHelper::strzcpy((char *)&out_frame[i], board.getManufacturerName(), 40);
    i += 40;
    StrHelper::strzcpy((char *)&out_frame[i], FIRMWARE_VERSION, 20);
    i += 20;
    out_frame[i++] = _prefs.isRepeatEn() ? 1 : 0;   // v9+
    out_frame[i++] = _prefs.path_hash_mode;  // v10+
    _serial->writeFrame(out_frame, i);
  } else if (cmd_frame[0] == CMD_APP_START &&
             len >= 8) { // sent when app establishes connection, respond with node ID
    //  cmd_frame[1..7]  reserved future
    char *app_name = (char *)&cmd_frame[8];
    cmd_frame[len] = 0; // make app_name null terminated
    MESH_DEBUG_PRINTLN("App %s connected", app_name);

    _iter_started = false; // stop any left-over ContactsIterator
    _iter_start_pending = false;
    int i = 0;
    out_frame[i++] = RESP_CODE_SELF_INFO;
    out_frame[i++] = ADV_TYPE_CHAT; // what this node Advert identifies as (maybe node's pronouns too?? :-)
    out_frame[i++] = _prefs.tx_power_dbm;
    out_frame[i++] = MAX_LORA_TX_POWER;
    memcpy(&out_frame[i], self_id.pub_key, PUB_KEY_SIZE);
    i += PUB_KEY_SIZE;

    int32_t lat, lon;
    lat = (sensors.node_lat * 1000000.0);
    lon = (sensors.node_lon * 1000000.0);
    memcpy(&out_frame[i], &lat, 4);
    i += 4;
    memcpy(&out_frame[i], &lon, 4);
    i += 4;
    out_frame[i++] = _prefs.multi_acks; // new v7+
    out_frame[i++] = _prefs.advert_loc_policy;
    out_frame[i++] = (_prefs.telemetry_mode_env << 4) | (_prefs.telemetry_mode_loc << 2) |
                     (_prefs.telemetry_mode_base); // v5+
    out_frame[i++] = _prefs.manual_add_contacts;

    uint32_t freq = _prefs.freq * 1000;
    memcpy(&out_frame[i], &freq, 4);
    i += 4;
    uint32_t bw = _prefs.bw * 1000;
    memcpy(&out_frame[i], &bw, 4);
    i += 4;
    out_frame[i++] = _prefs.sf;
    out_frame[i++] = _prefs.cr;

    int tlen = strlen(_prefs.node_name); // revisit: UTF_8 ??
    memcpy(&out_frame[i], _prefs.node_name, tlen);
    i += tlen;
    _serial->writeFrame(out_frame, i);
  } else if (cmd_frame[0] == CMD_SEND_TXT_MSG && len >= 14) {
    int i = 1;
    uint8_t txt_type = cmd_frame[i++];
    uint8_t attempt = cmd_frame[i++];
    uint32_t msg_timestamp;
    memcpy(&msg_timestamp, &cmd_frame[i], 4);
    i += 4;
    uint8_t *pub_key_prefix = &cmd_frame[i];
    i += 6;
    ContactInfo *recipient = lookupContactByPubKey(pub_key_prefix, 6);
    if (recipient && (txt_type == TXT_TYPE_PLAIN || txt_type == TXT_TYPE_CLI_DATA || txt_type == TXT_TYPE_CLI_COMMAND)) {
      char *text = (char *)&cmd_frame[i];
      int tlen = len - i;
      uint32_t est_timeout;
      text[tlen] = 0; // ensure null
      int result;
      uint32_t expected_ack;
      const int slot = txt_type == TXT_TYPE_PLAIN ? findAckSlot() : -1;
      if (txt_type == TXT_TYPE_PLAIN && slot < 0) {
        writeErrFrame(ERR_CODE_TABLE_FULL);
        return;
      }
      const int queued_before = _mgr->getOutboundTotal();
      if (txt_type == TXT_TYPE_CLI_DATA || txt_type == TXT_TYPE_CLI_COMMAND) {
        msg_timestamp = getRTCClock()->getCurrentTimeUnique(); // Use node's RTC instead of app timestamp to avoid tripping replay protection
        result = sendCommandData(*recipient, msg_timestamp, attempt, txt_type, text, est_timeout);
        expected_ack = 0; // no Ack expected
      } else {
        result = sendMessage(*recipient, msg_timestamp, attempt, text, expected_ack, est_timeout);
      }
      mesh::Packet* packet = submittedPacket(queued_before);
      if (result == MSG_SEND_FAILED || !packet) {
        writeErrFrame(ERR_CODE_TABLE_FULL);
      } else {
        if (slot >= 0) recordExpectedAck(slot, expected_ack, recipient->id.pub_key, packet);

        out_frame[0] = RESP_CODE_SENT;
        out_frame[1] = (result == MSG_SEND_SENT_FLOOD) ? 1 : 0;
        memcpy(&out_frame[2], &expected_ack, 4);
        memcpy(&out_frame[6], &est_timeout, 4);
        _serial->writeFrame(out_frame, 10);
      }
    } else {
      writeErrFrame(recipient == NULL
                        ? ERR_CODE_NOT_FOUND
                        : ERR_CODE_UNSUPPORTED_CMD); // unknown recipient, or unsupported TXT_TYPE_*
    }
  } else if (cmd_frame[0] == CMD_SEND_CHANNEL_TXT_MSG && len >= 7) { // send GroupChannel text msg
    // 7 = code, txt_type, channel_idx and the 4 byte timestamp; the text may be empty.
    // Without this the text length below is computed as len - 7 and turns negative.
    int i = 1;
    uint8_t txt_type = cmd_frame[i++]; // should be TXT_TYPE_PLAIN
    uint8_t channel_idx = cmd_frame[i++];
    uint32_t msg_timestamp;
    memcpy(&msg_timestamp, &cmd_frame[i], 4);
    i += 4;
    const char *text = (char *)&cmd_frame[i];

    if (txt_type != TXT_TYPE_PLAIN) {
      writeErrFrame(ERR_CODE_UNSUPPORTED_CMD);
    } else {
      ChannelDetails channel;
      bool success = getChannel(channel_idx, channel);
      if (!success) {
        writeErrFrame(ERR_CODE_NOT_FOUND);
      } else if (strlen(_prefs.node_name) + 2 > MAX_TEXT_LEN ||
                 len - (size_t)i > MAX_TEXT_LEN - (strlen(_prefs.node_name) + 2)) {
        writeErrFrame(ERR_CODE_ILLEGAL_ARG);
      } else if (sendGroupMessage(msg_timestamp, channel.channel, _prefs.node_name, text,
                                 len - (size_t)i)) {
        writeOKFrame();
      } else {
        writeErrFrame(ERR_CODE_TABLE_FULL);
      }
    }
  } else if (cmd_frame[0] == CMD_SEND_CHANNEL_DATA) { // send GroupChannel datagram
    if (len < 4) {
      writeErrFrame(ERR_CODE_ILLEGAL_ARG);
      return;
    }
    size_t i = 1;
    uint8_t channel_idx = cmd_frame[i++];
    uint8_t path_len = cmd_frame[i++];

    // validate path len, allowing 0xFF for flood
    if (!mesh::Packet::isValidPathLen(path_len) && path_len != OUT_PATH_UNKNOWN) {
      MESH_DEBUG_PRINTLN("CMD_SEND_CHANNEL_DATA invalid path size: %d", path_len);
      writeErrFrame(ERR_CODE_ILLEGAL_ARG);
      return;
    }

    // parse provided path if not flood
    uint8_t path[MAX_PATH_SIZE] = {0};
    if (path_len != OUT_PATH_UNKNOWN) {
      size_t path_bytes = 0;
      if (!companion::encodedPathByteLength(path_len, MAX_PATH_SIZE, path_bytes) ||
          path_bytes > len - i) {
        writeErrFrame(ERR_CODE_ILLEGAL_ARG);
        return;
      }
      memcpy(path, &cmd_frame[i], path_bytes);
      i += path_bytes;
    }

    uint16_t data_type = ((uint16_t)cmd_frame[i]) | (((uint16_t)cmd_frame[i + 1]) << 8);
    i += 2;
    const uint8_t *payload = &cmd_frame[i];
    size_t payload_len = len - i;

    ChannelDetails channel;
    if (!getChannel(channel_idx, channel)) {
      writeErrFrame(ERR_CODE_NOT_FOUND); // bad channel_idx
    } else if (data_type == DATA_TYPE_RESERVED) {
      writeErrFrame(ERR_CODE_ILLEGAL_ARG);
    } else if (payload_len > MAX_GROUP_DATA_LENGTH) {
      MESH_DEBUG_PRINTLN("CMD_SEND_CHANNEL_DATA payload too long: %u > %u",
                         (unsigned)payload_len, (unsigned)MAX_GROUP_DATA_LENGTH);
      writeErrFrame(ERR_CODE_ILLEGAL_ARG);
    } else if (sendGroupData(channel.channel, path, path_len, data_type, payload,
                             static_cast<int>(payload_len))) {
      writeOKFrame();
    } else {
      writeErrFrame(ERR_CODE_TABLE_FULL);
    }
  } else if (cmd_frame[0] == CMD_GET_CONTACTS) { // get Contact list
    if (_iter_started || _iter_start_pending) {
      writeErrFrame(ERR_CODE_BAD_STATE); // iterator is currently busy
    } else {
      if (len >= 5) { // has optional 'since' param
        memcpy(&_iter_filter_since, &cmd_frame[1], 4);
      } else {
        _iter_filter_since = 0;
      }

      // Backpressure must not turn a rejected START into a headerless list.
      _iter_start_pending = true;
      if (!_serial->isWriteBusy()) tryStartContactSync();
    }
  } else if (cmd_frame[0] == CMD_SET_ADVERT_NAME && len >= 2) {
    const NodePrefs before = _prefs;
    int nlen = len - 1;
    if (nlen > sizeof(_prefs.node_name) - 1) nlen = sizeof(_prefs.node_name) - 1; // max len
    memcpy(_prefs.node_name, &cmd_frame[1], nlen);
    _prefs.node_name[nlen] = 0; // null terminator
    if (commitPrefsOrRollback(before)) writeOKFrame();
    else writeErrFrame(ERR_CODE_FILE_IO_ERROR);
  } else if (cmd_frame[0] == CMD_SET_ADVERT_LATLON && len >= 9) {
    int32_t lat, lon, alt = 0;
    memcpy(&lat, &cmd_frame[1], 4);
    memcpy(&lon, &cmd_frame[5], 4);
    if (len >= 13) {
      memcpy(&alt, &cmd_frame[9], 4); // for FUTURE support
    }
    if (lat <= 90 * 1E6 && lat >= -90 * 1E6 && lon <= 180 * 1E6 && lon >= -180 * 1E6) {
      const NodePrefs before = _prefs;
      const double previous_lat = sensors.node_lat;
      const double previous_lon = sensors.node_lon;
      sensors.node_lat = ((double)lat) / 1000000.0;
      sensors.node_lon = ((double)lon) / 1000000.0;
      if (commitPrefsOrRollback(before)) {
        writeOKFrame();
      } else {
        sensors.node_lat = previous_lat;
        sensors.node_lon = previous_lon;
        writeErrFrame(ERR_CODE_FILE_IO_ERROR);
      }
    } else {
      writeErrFrame(ERR_CODE_ILLEGAL_ARG); // invalid geo coordinate
    }
  } else if (cmd_frame[0] == CMD_SET_PHONE_GPS) {
#if UI_PHONE_GPS == 1
    if (len < 9) {
      writeErrFrame(ERR_CODE_ILLEGAL_ARG);
    } else {
      int32_t lat, lon, alt = 0;
      memcpy(&lat, &cmd_frame[1], 4);
      memcpy(&lon, &cmd_frame[5], 4);
      if (len >= 13) memcpy(&alt, &cmd_frame[9], 4);
      if (setPhoneGpsFix(lat, lon, alt)) {
        writeOKFrame();
      } else {
        writeErrFrame(ERR_CODE_ILLEGAL_ARG);
      }
    }
#else
    writeErrFrame(ERR_CODE_UNSUPPORTED_CMD);
#endif
  } else if (cmd_frame[0] == CMD_SET_PHONE_GPS_LEGACY) {
#if UI_PHONE_GPS == 1
    // Backward compatibility for private experimental builds that used 44.
    // Public builds keep the feature disabled and never claim this upstream-adjacent ID.
    cmd_frame[0] = CMD_SET_PHONE_GPS;
    handleCmdFrame(len);
#else
    writeErrFrame(ERR_CODE_UNSUPPORTED_CMD);
#endif
  } else if (cmd_frame[0] == CMD_GET_DEVICE_TIME) {
    uint8_t reply[5];
    reply[0] = RESP_CODE_CURR_TIME;
    uint32_t now = getRTCClock()->getCurrentTime();
    memcpy(&reply[1], &now, 4);
    _serial->writeFrame(reply, 5);
  } else if (cmd_frame[0] == CMD_SET_DEVICE_TIME && len >= 5) {
    uint32_t secs;
    memcpy(&secs, &cmd_frame[1], 4);
    mesh::RTCClock* rtc = getRTCClock();
    uint32_t curr = rtc->getCurrentTime();
    bool backward = secs < curr;
    bool sane_time = secs >= BLE_TIME_SYNC_MIN_UNIX && secs <= BLE_TIME_SYNC_MAX_UNIX;
    if (sane_time && (!backward || BLE_TIME_SYNC_ACCEPT_BACKWARD)) {
      if (backward) {
        rtc->setCurrentTimeAndRebaseUnique(secs);
      } else {
        rtc->setCurrentTime(secs);
      }
      writeOKFrame();
    } else {
      writeErrFrame(ERR_CODE_ILLEGAL_ARG);
    }
  } else if (cmd_frame[0] == CMD_SEND_SELF_ADVERT) {
    mesh::Packet* pkt = createAdvertWithShareableLocation();
    if (pkt) {
      if (len >= 2 && cmd_frame[1] == 1) { // optional param (1 = flood, 0 = zero hop)
        unsigned long delay_millis = 0;
        TransportKey default_scope;
        memcpy(&default_scope.key, _prefs.default_scope_key, sizeof(default_scope.key));
        sendFloodScoped(default_scope, pkt, delay_millis);
      } else {
        sendZeroHop(pkt);
      }
      writeOKFrame();
    } else {
      writeErrFrame(ERR_CODE_TABLE_FULL);
    }
  } else if (cmd_frame[0] == CMD_RESET_PATH && len >= 1 + 32) {
    uint8_t *pub_key = &cmd_frame[1];
    ContactInfo *recipient = lookupContactByPubKey(pub_key, PUB_KEY_SIZE);
    if (recipient) {
      recipient->out_path_len = OUT_PATH_UNKNOWN;
      // recipient->lastmod = ??   shouldn't be needed, app already has this version of contact
      // The reset is effective in RAM now. Do not hold up the response while
      // rewriting all contacts; persistence is batched with other route changes.
      // OK acknowledges the live reset, not a durable filesystem commit.
      scheduleContactsSave();
      contacts_save_response_gate.request(_serial ? _serial->sessionGeneration() : 0);
      writeOKFrame();
    } else {
      writeErrFrame(ERR_CODE_NOT_FOUND); // unknown contact
    }
  } else if (cmd_frame[0] == CMD_ADD_UPDATE_CONTACT) {
    uint8_t *pub_key = &cmd_frame[1];
    ContactInfo *recipient = lookupContactByPubKey(pub_key, PUB_KEY_SIZE);
    uint32_t last_mod = getRTCClock()->getCurrentTime();  // fallback value if not present in cmd_frame
    if (recipient) {
      const ContactInfo previous_contact = *recipient;
      if (!updateContactFromFrame(*recipient, last_mod, cmd_frame, len)) {
        *recipient = previous_contact;
        writeErrFrame(ERR_CODE_ILLEGAL_ARG);
        return;
      }
      recipient->lastmod = last_mod;
      if (saveContacts()) {
        writeOKFrame();
      } else {
        *recipient = previous_contact;
        writeErrFrame(ERR_CODE_FILE_IO_ERROR);
      }
    } else {
      ContactInfo contact = {};
      if (!updateContactFromFrame(contact, last_mod, cmd_frame, len)) {
        writeErrFrame(ERR_CODE_ILLEGAL_ARG);
        return;
      }
      contact.lastmod = last_mod;
      contact.sync_since = 0;
      if (contact.type != ADV_TYPE_NONE && getNumContacts() >= MAX_CONTACTS) {
        // The normal allocator fires onContactOverwrite immediately. Instead
        // keep the displaced entry in this synchronous transaction's snapshot.
        ContactInfo* slot = oldestReplaceableContact();
        if (!slot) {
          writeErrFrame(ERR_CODE_TABLE_FULL);
          return;
        }
        const ContactInfo displaced = *slot;
        *slot = contact;
        if (!saveContacts()) {
          *slot = displaced;
          writeErrFrame(ERR_CODE_FILE_IO_ERROR);
          return;
        }
        onContactOverwrite(displaced.id.pub_key);
        writeOKFrame();
      } else if (addContact(contact)) {
        if (saveContacts()) {
          writeOKFrame();
        } else {
          removeContact(contact);
          writeErrFrame(ERR_CODE_FILE_IO_ERROR);
        }
      } else {
        writeErrFrame(ERR_CODE_TABLE_FULL);
      }
    }
  } else if (cmd_frame[0] == CMD_REMOVE_CONTACT && len >= 1 + PUB_KEY_SIZE) {
    uint8_t *pub_key = &cmd_frame[1];
    ContactInfo *recipient = lookupContactByPubKey(pub_key, PUB_KEY_SIZE);
    if (recipient) {
      ContactInfo removed_contact = *recipient;
      if (!removeContact(removed_contact)) {
        writeErrFrame(ERR_CODE_NOT_FOUND);
      } else if (saveContacts()) {
        _store->deleteBlobByKey(pub_key, PUB_KEY_SIZE);
        writeOKFrame();
      } else {
        if (!addContact(removed_contact)) {
          MESH_DEBUG_PRINTLN("ERROR: unable to restore contact after save failure");
        } else {
          // addContact initializes a newly loaded identity's RAM state. This is
          // rollback of an existing identity, so retain its replay watermark.
          ContactInfo* restored = lookupContactByPubKey(removed_contact.id.pub_key, PUB_KEY_SIZE);
          if (restored) restored->remote_cli_timestamp = removed_contact.remote_cli_timestamp;
        }
        writeErrFrame(ERR_CODE_FILE_IO_ERROR);
      }
    } else {
      writeErrFrame(ERR_CODE_NOT_FOUND); // not found, or unable to remove
    }
  } else if (cmd_frame[0] == CMD_SHARE_CONTACT && len >= 1 + PUB_KEY_SIZE) {
    uint8_t *pub_key = &cmd_frame[1];
    ContactInfo *recipient = lookupContactByPubKey(pub_key, PUB_KEY_SIZE);
    if (recipient) {
      if (shareContactZeroHop(*recipient)) {
        writeOKFrame();
      } else {
        writeErrFrame(ERR_CODE_TABLE_FULL); // unable to send
      }
    } else {
      writeErrFrame(ERR_CODE_NOT_FOUND);
    }
  } else if (cmd_frame[0] == CMD_GET_CONTACT_BY_KEY && len >= 1 + PUB_KEY_SIZE) {
    uint8_t *pub_key = &cmd_frame[1];
    ContactInfo *contact = lookupContactByPubKey(pub_key, PUB_KEY_SIZE);
    if (contact) {
      writeContactRespFrame(RESP_CODE_CONTACT, *contact);
    } else {
      writeErrFrame(ERR_CODE_NOT_FOUND); // not found
    }
  } else if (cmd_frame[0] == CMD_EXPORT_CONTACT) {
    if (len < 1 + PUB_KEY_SIZE) {
      // export SELF
      mesh::Packet* pkt;
      if (_prefs.advert_loc_policy == ADVERT_LOC_NONE) {
        pkt = createSelfAdvert(_prefs.node_name);
      } else {
        pkt = createSelfAdvert(_prefs.node_name, sensors.node_lat, sensors.node_lon);
      }
      if (pkt) {
        pkt->header |= ROUTE_TYPE_FLOOD; // would normally be sent in this mode

        out_frame[0] = RESP_CODE_EXPORT_CONTACT;
        uint8_t out_len = pkt->writeTo(&out_frame[1]);
        releasePacket(pkt); // undo the obtainNewPacket()
        _serial->writeFrame(out_frame, out_len + 1);
      } else {
        writeErrFrame(ERR_CODE_TABLE_FULL); // Error
      }
    } else {
      uint8_t *pub_key = &cmd_frame[1];
      ContactInfo *recipient = lookupContactByPubKey(pub_key, PUB_KEY_SIZE);
      uint8_t out_len;
      if (recipient && (out_len = exportContact(*recipient, &out_frame[1])) > 0) {
        out_frame[0] = RESP_CODE_EXPORT_CONTACT;
        _serial->writeFrame(out_frame, out_len + 1);
      } else {
        writeErrFrame(ERR_CODE_NOT_FOUND); // not found
      }
    }
  } else if (cmd_frame[0] == CMD_IMPORT_CONTACT && len > 2 + 32 + 64) {
    if (importContact(&cmd_frame[1], len - 1)) {
      writeOKFrame();
    } else {
      writeErrFrame(ERR_CODE_ILLEGAL_ARG);
    }
  } else if (cmd_frame[0] == CMD_SYNC_NEXT_MESSAGE) {
    mesh::companion::syncNextOfflineFrame(
        out_frame, RESP_CODE_NO_MORE_MESSAGES,
        [this](uint8_t* frame, uint32_t& generation, uint8_t& flags) {
          return peekOfflineQueue(frame, generation, flags);
        },
        [this](const uint8_t* frame, size_t frame_len) {
          return _serial->writeFrame(frame, frame_len);
        },
        [this]() { commitOfflineQueue(); },
        [this](uint32_t ui_generation, uint8_t ui_flags) {
#ifdef DISPLAY_CLASS
          if (_ui) {
            // Queued-to-transport is not human read/dismissal and is not proof
            // the phone received the frame. Generation binds one event.
            _ui->msgRead(offline_queue_len, false);
            _ui->messageTransferState(
                ui_generation, ui_flags,
                UIMessageTransferState::queuedToCompanion,
                offline_queue_len);
          }
#else
          (void)ui_generation;
          (void)ui_flags;
#endif
          if (_listener) _listener->onQueueSizeChanged(offline_queue_len);
        });
  } else if (cmd_frame[0] == CMD_SET_RADIO_PARAMS && len >= 11) {
    int i = 1;
    uint32_t freq;
    memcpy(&freq, &cmd_frame[i], 4);
    i += 4;
    const float frequency_mhz = companionFrequencyMHz(freq);
    uint32_t bw;
    memcpy(&bw, &cmd_frame[i], 4);
    i += 4;
    const float bandwidth_khz = companionBandwidthKHz(bw);
    uint8_t sf = cmd_frame[i++];
    uint8_t cr = cmd_frame[i++];
    uint8_t repeat = 0;  // default - false
    if (len > i) {
      repeat = cmd_frame[i++];   // FIRMWARE_VER_CODE  9+
    }

    if (repeat && !isValidClientRepeatFreq(freq)) {
      writeErrFrame(ERR_CODE_ILLEGAL_ARG);
    } else if (validateCompanionRadioParams(frequency_mhz,
                                           bandwidth_khz, sf, cr)) {
      const uint8_t old_sf = _prefs.sf;
      const uint8_t old_cr = _prefs.cr;
      const float old_freq = _prefs.freq;
      const float old_bw = _prefs.bw;
      const bool old_repeat = _prefs.isRepeatEn();
      if (!setCompanionRadioParamsChecked(frequency_mhz,
                                          bandwidth_khz, sf, cr)) {
        // A SPI failure may have changed only part of the radio profile.
        // Restore before reporting failure; the wrapper blocks TX/RX if the
        // restore also fails. Preferences have not been changed or saved.
        if (setCompanionRadioParamsChecked(old_freq, old_bw, old_sf, old_cr)) {
          applyCompanionRxPowerSaving(old_sf, old_bw);
        }
        writeErrFrame(ERR_CODE_BAD_STATE);
      } else {
        _prefs.sf = sf;
        _prefs.cr = cr;
        _prefs.freq = frequency_mhz;
        _prefs.bw = bandwidth_khz;
        _prefs.setRepeatEn(repeat != 0);
        if (savePrefs()) {
          applyCompanionRxPowerSaving(_prefs.sf, _prefs.bw);
          MESH_DEBUG_PRINTLN("OK: CMD_SET_RADIO_PARAMS: f=%d, bw=%d, sf=%d, cr=%d", freq, bw, (uint32_t)sf,
                             (uint32_t)cr);
          writeOKFrame();
        } else {
          _prefs.sf = old_sf;
          _prefs.cr = old_cr;
          _prefs.freq = old_freq;
          _prefs.bw = old_bw;
          _prefs.setRepeatEn(old_repeat);
          const bool restored = setCompanionRadioParamsChecked(old_freq, old_bw, old_sf, old_cr);
          if (restored) applyCompanionRxPowerSaving(old_sf, old_bw);
          writeErrFrame(restored ? ERR_CODE_FILE_IO_ERROR : ERR_CODE_BAD_STATE);
        }
      }
    } else {
      MESH_DEBUG_PRINTLN("Error: CMD_SET_RADIO_PARAMS: f=%d, bw=%d, sf=%d, cr=%d", freq, bw, (uint32_t)sf,
                         (uint32_t)cr);
      writeErrFrame(ERR_CODE_ILLEGAL_ARG);
    }
  } else if (cmd_frame[0] == CMD_SET_RADIO_TX_POWER && len >= 2) {
    int8_t power = (int8_t)cmd_frame[1];
    if (power < -9 || power > MAX_LORA_TX_POWER) {
      writeErrFrame(ERR_CODE_ILLEGAL_ARG);
    } else {
      const int8_t old_power = _prefs.tx_power_dbm;
      _prefs.tx_power_dbm = power;
      const bool saved = savePrefs();
      if (saved) {
        radio_driver.setTxPower(_prefs.tx_power_dbm);
        writeOKFrame();
      } else {
        _prefs.tx_power_dbm = old_power;
        writeErrFrame(ERR_CODE_FILE_IO_ERROR);
      }
    }
  } else if (cmd_frame[0] == CMD_SET_TUNING_PARAMS && len >= 9) {
    int i = 1;
    uint32_t rx, af;
    memcpy(&rx, &cmd_frame[i], 4);
    i += 4;
    memcpy(&af, &cmd_frame[i], 4);
    i += 4;
    const NodePrefs before = _prefs;
    _prefs.rx_delay_base = ((float)rx) / 1000.0f;
    _prefs.airtime_factor = ((float)af) / 1000.0f;
    if (commitPrefsOrRollback(before)) writeOKFrame();
    else writeErrFrame(ERR_CODE_FILE_IO_ERROR);
  } else if (cmd_frame[0] == CMD_GET_TUNING_PARAMS) {
    uint32_t rx = _prefs.rx_delay_base * 1000, af = _prefs.airtime_factor * 1000;
    int i = 0;
    out_frame[i++] = RESP_CODE_TUNING_PARAMS;
    memcpy(&out_frame[i], &rx, 4); i += 4;
    memcpy(&out_frame[i], &af, 4); i += 4;
    _serial->writeFrame(out_frame, i);
  } else if (cmd_frame[0] == CMD_SET_OTHER_PARAMS && len >= 2) {
    const NodePrefs before = _prefs;
    _prefs.manual_add_contacts = cmd_frame[1];
    if (len >= 3) {
      _prefs.telemetry_mode_base = cmd_frame[2] & 0x03; // v5+
      _prefs.telemetry_mode_loc = (cmd_frame[2] >> 2) & 0x03;
      _prefs.telemetry_mode_env = (cmd_frame[2] >> 4) & 0x03;

      if (len >= 4) {
        _prefs.advert_loc_policy = cmd_frame[3];
        if (len >= 5) {
          _prefs.multi_acks = cmd_frame[4];
        }
      }
    }
    if (commitPrefsOrRollback(before)) writeOKFrame();
    else writeErrFrame(ERR_CODE_FILE_IO_ERROR);
  } else if (cmd_frame[0] == CMD_SET_PATH_HASH_MODE && len >= 3 && cmd_frame[1] == 0) {
    if (cmd_frame[2] >= 3) {
      writeErrFrame(ERR_CODE_ILLEGAL_ARG);
    } else {
      const NodePrefs before = _prefs;
      _prefs.path_hash_mode = cmd_frame[2];
      if (commitPrefsOrRollback(before)) writeOKFrame();
      else writeErrFrame(ERR_CODE_FILE_IO_ERROR);
    }
  } else if (cmd_frame[0] == CMD_REBOOT && len == 7 &&
             companion::FrameReader(cmd_frame, len).equalsAt(1, "reboot", 6)) {
    if (!flushPendingStorage()) {
      writeErrFrame(ERR_CODE_FILE_IO_ERROR);
      return;
    }
    board.reboot();
  } else if (cmd_frame[0] == CMD_GET_BATT_AND_STORAGE) {
    uint8_t reply[11];
    int i = 0;
    reply[i++] = RESP_CODE_BATT_AND_STORAGE;
    uint16_t battery_millivolts = board.getBattMilliVolts();
    uint32_t used = _store->getStorageUsedKb();
    uint32_t total = _store->getStorageTotalKb();
    memcpy(&reply[i], &battery_millivolts, 2); i += 2;
    memcpy(&reply[i], &used, 4); i += 4;
    memcpy(&reply[i], &total, 4); i += 4;
    _serial->writeFrame(reply, i);
  } else if (cmd_frame[0] == CMD_EXPORT_PRIVATE_KEY) {
#if ENABLE_PRIVATE_KEY_EXPORT
    uint8_t reply[65];
    reply[0] = RESP_CODE_PRIVATE_KEY;
    self_id.writeTo(&reply[1], 64);
    _serial->writeFrame(reply, 65);
#else
    writeDisabledFrame();
#endif
  } else if (cmd_frame[0] == CMD_IMPORT_PRIVATE_KEY && len >= 65) {
#if ENABLE_PRIVATE_KEY_IMPORT
    if (!mesh::LocalIdentity::validatePrivateKey(&cmd_frame[1])) {
        writeErrFrame(ERR_CODE_ILLEGAL_ARG); // invalid key
    } else {
        mesh::LocalIdentity identity;
        identity.readFrom(&cmd_frame[1], 64);
        // Commit deferred edits before changing identity. Keep the complete
        // RAM book: rereading the file here could replace it with a prefix.
        if (flushPendingStorage() && _store->saveMainIdentity(identity)) {
          self_id = identity;
          resetContactIdentityState();
          writeOKFrame();
        } else {
          writeErrFrame(ERR_CODE_FILE_IO_ERROR);
        }
    }
#else
    writeDisabledFrame();
#endif
  } else if (cmd_frame[0] == CMD_SEND_RAW_DATA && len >= 6) {
    size_t i = 1;
    uint8_t path_len = cmd_frame[i++];
    size_t path_bytes = 0;
    if (companion::encodedPathByteLength(path_len, MAX_PATH_SIZE, path_bytes) &&
        path_bytes <= len - i && len - i - path_bytes >= 4) { // minimum 4 byte payload
      uint8_t *path = &cmd_frame[i];
      i += path_bytes;
      auto pkt = createRawData(&cmd_frame[i], len - i);
      if (pkt) {
        sendDirect(pkt, path, path_len);
        writeOKFrame();
      } else {
        writeErrFrame(ERR_CODE_TABLE_FULL);
      }
    } else {
      writeErrFrame(ERR_CODE_UNSUPPORTED_CMD); // flood, not supported (yet)
    }
  } else if (cmd_frame[0] == CMD_SEND_LOGIN && len >= 1 + PUB_KEY_SIZE) {
    uint8_t *pub_key = &cmd_frame[1];
    ContactInfo *recipient = lookupContactByPubKey(pub_key, PUB_KEY_SIZE);
    char *password = (char *)&cmd_frame[1 + PUB_KEY_SIZE];
    cmd_frame[len] = 0; // ensure null terminator in password
    if (recipient) {
      uint32_t est_timeout;
      int result = sendLogin(*recipient, password, est_timeout);
      if (result == MSG_SEND_FAILED) {
        writeErrFrame(ERR_CODE_TABLE_FULL);
      } else {
        clearPendingReqs();
        memcpy(&pending_login, recipient->id.pub_key, 4); // match this to onContactResponse()
        out_frame[0] = RESP_CODE_SENT;
        out_frame[1] = (result == MSG_SEND_SENT_FLOOD) ? 1 : 0;
        memcpy(&out_frame[2], &pending_login, 4);
        memcpy(&out_frame[6], &est_timeout, 4);
        _serial->writeFrame(out_frame, 10);
      }
    } else {
      writeErrFrame(ERR_CODE_NOT_FOUND); // contact not found
    }
  } else if (cmd_frame[0] == CMD_SEND_ANON_REQ && len > 1 + PUB_KEY_SIZE) {
    uint8_t *pub_key = &cmd_frame[1];
    ContactInfo *recipient = lookupContactByPubKey(pub_key, PUB_KEY_SIZE);
    ContactInfo anon;
    if (recipient == NULL) { // FIRMWARE_VER_CODE 13+,  allow non-contact requests
      memset(&anon, 0, sizeof(anon));
      memcpy(anon.id.pub_key, pub_key, PUB_KEY_SIZE);
      anon.out_path_len = 0;   // default to zero-hop direct
      anon.type = ADV_TYPE_NONE;  // unknown
      anon.lastmod = getRTCClock()->getCurrentTime();

      if (addContact(anon)) recipient = &anon;
    }
    uint8_t *data = &cmd_frame[1 + PUB_KEY_SIZE];
    if (recipient) {
      uint32_t tag, est_timeout;
      int result = sendAnonReq(*recipient, data, len - (1 + PUB_KEY_SIZE), tag, est_timeout);
      if (result == MSG_SEND_FAILED) {
        writeErrFrame(ERR_CODE_TABLE_FULL);
      } else {
        pending_login = 0;
        pending_req.expect(recipient->id.pub_key, tag);
        out_frame[0] = RESP_CODE_SENT;
        out_frame[1] = (result == MSG_SEND_SENT_FLOOD) ? 1 : 0;
        memcpy(&out_frame[2], &tag, 4);
        memcpy(&out_frame[6], &est_timeout, 4);
        _serial->writeFrame(out_frame, 10);
      }
    } else {
      writeErrFrame(ERR_CODE_TABLE_FULL); // contacts full
    }
  } else if (cmd_frame[0] == CMD_SEND_STATUS_REQ && len >= 1 + PUB_KEY_SIZE) {
    uint8_t *pub_key = &cmd_frame[1];
    ContactInfo *recipient = lookupContactByPubKey(pub_key, PUB_KEY_SIZE);
    if (recipient) {
      uint32_t tag, est_timeout;
      int result = sendRequest(*recipient, REQ_TYPE_GET_STATUS, tag, est_timeout);
      if (result == MSG_SEND_FAILED) {
        writeErrFrame(ERR_CODE_TABLE_FULL);
      } else {
        pending_login = 0;
        pending_status.expect(recipient->id.pub_key, tag);
        out_frame[0] = RESP_CODE_SENT;
        out_frame[1] = (result == MSG_SEND_SENT_FLOOD) ? 1 : 0;
        memcpy(&out_frame[2], &tag, 4);
        memcpy(&out_frame[6], &est_timeout, 4);
        _serial->writeFrame(out_frame, 10);
      }
    } else {
      writeErrFrame(ERR_CODE_NOT_FOUND); // contact not found
    }
  } else if (cmd_frame[0] == CMD_SEND_PATH_DISCOVERY_REQ && len >= 2 + PUB_KEY_SIZE &&
             cmd_frame[1] == 0) {
    uint8_t *pub_key = &cmd_frame[2];
    ContactInfo *recipient = lookupContactByPubKey(pub_key, PUB_KEY_SIZE);
    if (recipient) {
      uint32_t tag, est_timeout;
      // 'Path Discovery' is just a special case of flood + Telemetry req
      uint8_t req_data[9];
      req_data[0] = REQ_TYPE_GET_TELEMETRY_DATA;
      req_data[1] = ~(TELEM_PERM_BASE);  // NEW: inverse permissions mask (ie. we only want BASE telemetry)
      memset(&req_data[2], 0, 3);  // reserved
      getRNG()->random(&req_data[5], 4);   // random blob to help make packet-hash unique
      auto save = recipient->out_path_len;    // temporarily force sendRequest() to flood
      recipient->out_path_len = OUT_PATH_UNKNOWN;
      int result = sendRequest(*recipient, req_data, sizeof(req_data), tag, est_timeout);
      recipient->out_path_len = save;
      if (result == MSG_SEND_FAILED) {
        writeErrFrame(ERR_CODE_TABLE_FULL);
      } else {
        pending_login = 0;
        pending_discovery.expect(recipient->id.pub_key, tag);
        out_frame[0] = RESP_CODE_SENT;
        out_frame[1] = (result == MSG_SEND_SENT_FLOOD) ? 1 : 0;
        memcpy(&out_frame[2], &tag, 4);
        memcpy(&out_frame[6], &est_timeout, 4);
        _serial->writeFrame(out_frame, 10);
      }
    } else {
      writeErrFrame(ERR_CODE_NOT_FOUND); // contact not found
    }
  } else if (cmd_frame[0] == CMD_SEND_TELEMETRY_REQ && len >= 4 + PUB_KEY_SIZE) {  // can deprecate, in favour of CMD_SEND_BINARY_REQ
    uint8_t *pub_key = &cmd_frame[4];
    ContactInfo *recipient = lookupContactByPubKey(pub_key, PUB_KEY_SIZE);
    if (recipient) {
      uint32_t tag, est_timeout;
      int result = sendRequest(*recipient, REQ_TYPE_GET_TELEMETRY_DATA, tag, est_timeout);
      if (result == MSG_SEND_FAILED) {
        writeErrFrame(ERR_CODE_TABLE_FULL);
      } else {
        pending_login = 0;
        pending_telemetry.expect(recipient->id.pub_key, tag);
        out_frame[0] = RESP_CODE_SENT;
        out_frame[1] = (result == MSG_SEND_SENT_FLOOD) ? 1 : 0;
        memcpy(&out_frame[2], &tag, 4);
        memcpy(&out_frame[6], &est_timeout, 4);
        _serial->writeFrame(out_frame, 10);
      }
    } else {
      writeErrFrame(ERR_CODE_NOT_FOUND); // contact not found
    }
  } else if (cmd_frame[0] == CMD_SEND_TELEMETRY_REQ && len == 4) {  // 'self' telemetry request
    telemetry.reset();
    telemetry.addVoltage(TELEM_CHANNEL_SELF, (float)board.getBattMilliVolts() / 1000.0f);
    float temperature = board.getMCUTemperature();
    if(!isnan(temperature)) { // Supported boards with built-in temperature sensor. ESP32-C3 may return NAN
      telemetry.addTemperature(TELEM_CHANNEL_SELF, temperature); // Built-in MCU Temperature
    }

    // query other sensors -- target specific
    if (sensors.getLocationProvider() != NULL && sensors.getLocationProvider()->isPowerSavingEnabled()) {
      sensors.getLocationProvider()->syncTime(); // Request for GPS sync if GPS is in PowerSaving
    }
    sensors.querySensors(0xFF, telemetry);

    int i = 0;
    out_frame[i++] = PUSH_CODE_TELEMETRY_RESPONSE;
    out_frame[i++] = 0; // reserved
    memcpy(&out_frame[i], self_id.pub_key, 6);
    i += 6; // pub_key_prefix
    uint8_t tlen = telemetry.getSize();
    memcpy(&out_frame[i], telemetry.getBuffer(), tlen);
    i += tlen;
    _serial->writeFrame(out_frame, i);
  } else if (cmd_frame[0] == CMD_SEND_BINARY_REQ && len >= 2 + PUB_KEY_SIZE) {
    uint8_t *pub_key = &cmd_frame[1];
    ContactInfo *recipient = lookupContactByPubKey(pub_key, PUB_KEY_SIZE);
    if (recipient) {
      uint8_t *req_data = &cmd_frame[1 + PUB_KEY_SIZE];
      uint32_t tag, est_timeout;
      int result = sendRequest(*recipient, req_data, len - (1 + PUB_KEY_SIZE), tag, est_timeout);
      if (result == MSG_SEND_FAILED) {
        writeErrFrame(ERR_CODE_TABLE_FULL);
      } else {
        pending_login = 0;
        pending_req.expect(recipient->id.pub_key, tag);
        out_frame[0] = RESP_CODE_SENT;
        out_frame[1] = (result == MSG_SEND_SENT_FLOOD) ? 1 : 0;
        memcpy(&out_frame[2], &tag, 4);
        memcpy(&out_frame[6], &est_timeout, 4);
        _serial->writeFrame(out_frame, 10);
      }
    } else {
      writeErrFrame(ERR_CODE_NOT_FOUND); // contact not found
    }
  } else if (cmd_frame[0] == CMD_HAS_CONNECTION && len >= 1 + PUB_KEY_SIZE) {
    uint8_t *pub_key = &cmd_frame[1];
    if (hasConnectionTo(pub_key)) {
      writeOKFrame();
    } else {
      writeErrFrame(ERR_CODE_NOT_FOUND);
    }
  } else if (cmd_frame[0] == CMD_LOGOUT && len >= 1 + PUB_KEY_SIZE) {
    uint8_t *pub_key = &cmd_frame[1];
    stopConnection(pub_key);
    writeOKFrame();
  } else if (cmd_frame[0] == CMD_GET_CHANNEL && len >= 2) {
    uint8_t channel_idx = cmd_frame[1];
    ChannelDetails channel;
    if (getChannel(channel_idx, channel)) {
      int i = 0;
      out_frame[i++] = RESP_CODE_CHANNEL_INFO;
      out_frame[i++] = channel_idx;
      strcpy((char *)&out_frame[i], channel.name);
      i += 32;
      memcpy(&out_frame[i], channel.channel.secret, 16);
      i += 16; // NOTE: only 128-bit supported
      _serial->writeFrame(out_frame, i);
    } else {
      writeErrFrame(ERR_CODE_NOT_FOUND);
    }
  } else if (cmd_frame[0] == CMD_SET_CHANNEL && len >= 2 + 32 + 32) {
    writeErrFrame(ERR_CODE_UNSUPPORTED_CMD); // not supported (yet)
  } else if (cmd_frame[0] == CMD_SET_CHANNEL && len >= 2 + 32 + 16) {
    uint8_t channel_idx = cmd_frame[1];
    ChannelDetails previous_channel = {};
    const bool had_previous_channel = getChannel(channel_idx, previous_channel);
    ChannelDetails channel = {};
    StrHelper::strncpy(channel.name, (char *)&cmd_frame[2], 32);
    memset(channel.channel.secret, 0, sizeof(channel.channel.secret));
    memcpy(channel.channel.secret, &cmd_frame[2 + 32], 16); // NOTE: only 128-bit supported
    if (setChannel(channel_idx, channel)) {
      if (saveChannels()) {
        writeOKFrame();
      } else {
        if (had_previous_channel) setChannel(channel_idx, previous_channel);
        writeErrFrame(ERR_CODE_FILE_IO_ERROR);
      }
    } else {
      writeErrFrame(ERR_CODE_NOT_FOUND); // bad channel_idx
    }
  } else if (cmd_frame[0] == CMD_SIGN_START) {
    out_frame[0] = RESP_CODE_SIGN_START;
    out_frame[1] = 0; // reserved
    uint32_t len = MAX_SIGN_DATA_LEN;
    memcpy(&out_frame[2], &len, 4);
    _serial->writeFrame(out_frame, 6);

    if (sign_data) {
      free(sign_data);
    }
    sign_data = (uint8_t *)malloc(MAX_SIGN_DATA_LEN);
    sign_data_len = 0;
  } else if (cmd_frame[0] == CMD_SIGN_DATA && len > 1) {
    if (sign_data == NULL || sign_data_len + (len - 1) > MAX_SIGN_DATA_LEN) {
      writeErrFrame(sign_data == NULL ? ERR_CODE_BAD_STATE : ERR_CODE_TABLE_FULL); // error: too long
    } else {
      memcpy(&sign_data[sign_data_len], &cmd_frame[1], len - 1);
      sign_data_len += (len - 1);
      writeOKFrame();
    }
  } else if (cmd_frame[0] == CMD_SIGN_FINISH) {
    if (sign_data) {
      self_id.sign(&out_frame[1], sign_data, sign_data_len);

      free(sign_data); // don't need sign_data now
      sign_data = NULL;

      out_frame[0] = RESP_CODE_SIGNATURE;
      _serial->writeFrame(out_frame, 1 + SIGNATURE_SIZE);
    } else {
      writeErrFrame(ERR_CODE_BAD_STATE);
    }
  } else if (cmd_frame[0] == CMD_SEND_TRACE_PATH && len > 10 && len - 10 < MAX_PACKET_PAYLOAD-5) {
    uint8_t path_len = len - 10;
    uint8_t flags = cmd_frame[9];
    uint8_t path_sz = flags & 0x03;  // NEW v1.11+
    if ((path_len >> path_sz) > MAX_PATH_SIZE || (path_len % (1 << path_sz)) != 0) { // make sure is multiple of path_sz
      writeErrFrame(ERR_CODE_ILLEGAL_ARG);
    } else {
      uint32_t tag, auth;
      memcpy(&tag, &cmd_frame[1], 4);
      memcpy(&auth, &cmd_frame[5], 4);
      auto pkt = createTrace(tag, auth, flags);
      if (pkt) {
        sendDirect(pkt, &cmd_frame[10], path_len);

        uint32_t t = _radio->getEstAirtimeFor(pkt->payload_len + pkt->path_len + 2);
        uint32_t est_timeout = calcDirectTimeoutMillisFor(t, path_len >> path_sz);

        out_frame[0] = RESP_CODE_SENT;
        out_frame[1] = 0;
        memcpy(&out_frame[2], &tag, 4);
        memcpy(&out_frame[6], &est_timeout, 4);
        _serial->writeFrame(out_frame, 10);
      } else {
        writeErrFrame(ERR_CODE_TABLE_FULL);
      }
    }
  } else if (cmd_frame[0] == CMD_SET_DEVICE_PIN && len >= 5) {

    // get pin from command frame
    uint32_t pin;
    memcpy(&pin, &cmd_frame[1], 4);

    // ensure pin is zero, or a valid 6 digit pin
    if (pin == 0 || (pin >= 100000 && pin <= 999999)) {
      const NodePrefs before = _prefs;
      _prefs.ble_pin = pin;
      if (commitPrefsOrRollback(before)) writeOKFrame();
      else writeErrFrame(ERR_CODE_FILE_IO_ERROR);
    } else {
      writeErrFrame(ERR_CODE_ILLEGAL_ARG);
    }
  } else if (cmd_frame[0] == CMD_GET_CUSTOM_VARS) {
    out_frame[0] = RESP_CODE_CUSTOM_VARS;
    smartui::CustomVarsWriter vars((char *)&out_frame[1], sizeof(out_frame) - 1);
#if SMARTUI_CONNECTION_SELECTOR
    vars.append("smartui_cli", "1");
    vars.append("remote_cli", "1");
#endif
#if UI_PHONE_GPS == 1
    vars.append("gps_source", isPhoneGpsEnabled() ? "PHONE" : "HW");
    vars.append("phone_gps", !isPhoneGpsEnabled() ? "OFF" :
                (isPhoneGpsFresh() ? "FRESH" :
                 (phone_gps_last_update_ms == 0 ? "WAIT" : "STALE")));
#endif
    for (int i = 0; i < sensors.getNumSettings() && vars.size() < 140; i++) {
      if (!vars.append(sensors.getSettingName(i), sensors.getSettingValue(i))) break;
    }
    _serial->writeFrame(out_frame, 1 + vars.size());
  } else if (cmd_frame[0] == CMD_SET_CUSTOM_VAR && len >= 4) {
    cmd_frame[len] = 0;
    char *sp = (char *)&cmd_frame[1];
    char *np = strchr(sp, ':'); // look for separator char
    if (np) {
      *np++ = 0; // modify 'cmd_frame', replace ':' with null
      const NodePrefs prefs_before = _prefs;
      bool success = false;
      if (strcmp(sp, "gps_source") == 0) {
#if UI_PHONE_GPS == 1
        if (strcmp(np, "PHONE") == 0 || strcmp(np, "phone") == 0 || strcmp(np, "1") == 0) {
          success = setGpsSource(GPS_SOURCE_PHONE);
        } else if (strcmp(np, "HW") == 0 || strcmp(np, "hw") == 0 || strcmp(np, "0") == 0) {
          success = setGpsSource(GPS_SOURCE_HW);
        }
#else
        // Keep compatibility with an explicit HW reset, but reject PHONE.
        if (strcmp(np, "HW") == 0 || strcmp(np, "hw") == 0 || strcmp(np, "0") == 0) {
          success = setGpsSource(GPS_SOURCE_HW);
        }
#endif
      } else {
        success = sensors.setSettingValue(sp, np);
      }
      if (success) {
        bool durable = true;
        #if ENV_INCLUDE_GPS == 1
        // Update node preferences for GPS settings
        if (strcmp(sp, "gps") == 0) {
          if (np[0] == '1') setGpsSource(GPS_SOURCE_HW, false);
          _prefs.gps_enabled = (np[0] == '1') ? 1 : 0;
          durable = commitPrefsOrRollback(prefs_before);
        } else if (strcmp(sp, "gps_interval") == 0) {
          uint32_t interval_seconds = atoi(np);
          _prefs.gps_interval = constrain(interval_seconds, 0, 86400);
          durable = commitPrefsOrRollback(prefs_before);
        }
        #endif
        if (durable) writeOKFrame();
        else writeErrFrame(ERR_CODE_FILE_IO_ERROR);
      } else {
        writeErrFrame(ERR_CODE_ILLEGAL_ARG);
      }
    } else {
      writeErrFrame(ERR_CODE_ILLEGAL_ARG);
    }
  } else if (cmd_frame[0] == CMD_GET_ADVERT_PATH && len >= PUB_KEY_SIZE+2) {
    // FUTURE use:  uint8_t reserved = cmd_frame[1];
    uint8_t *pub_key = &cmd_frame[2];
    AdvertPath* found = NULL;
    for (int i = 0; i < ADVERT_PATH_TABLE_SIZE; i++) {
      auto p = &advert_paths[i];
      if (memcmp(p->pubkey_prefix, pub_key, sizeof(p->pubkey_prefix)) == 0) {
        found = p;
        break;
      }
    }
    if (found) {
      int i = 0;
      out_frame[i++] = RESP_CODE_ADVERT_PATH;
      memcpy(&out_frame[i], &found->recv_timestamp, 4); i += 4;
      out_frame[i++] = found->path_len;
      i += mesh::Packet::writePath(&out_frame[i], found->path, found->path_len);
      _serial->writeFrame(out_frame, i);
    } else {
      writeErrFrame(ERR_CODE_NOT_FOUND);
    }
  } else if (cmd_frame[0] == CMD_GET_STATS && len >= 2) {
    uint8_t stats_type = cmd_frame[1];
    if (stats_type == STATS_TYPE_CORE) {
      int i = 0;
      out_frame[i++] = RESP_CODE_STATS;
      out_frame[i++] = STATS_TYPE_CORE;
      uint16_t battery_mv = board.getBattMilliVolts();
      uint32_t uptime_secs = _ms->getMillis() / 1000;
      uint8_t queue_len = (uint8_t)_mgr->getOutboundTotal();
      memcpy(&out_frame[i], &battery_mv, 2); i += 2;
      memcpy(&out_frame[i], &uptime_secs, 4); i += 4;
      memcpy(&out_frame[i], &_err_flags, 2); i += 2;
      out_frame[i++] = queue_len;
      _serial->writeFrame(out_frame, i);
    } else if (stats_type == STATS_TYPE_RADIO) {
      int i = 0;
      out_frame[i++] = RESP_CODE_STATS;
      out_frame[i++] = STATS_TYPE_RADIO;
      int16_t noise_floor = (int16_t)_radio->getNoiseFloor();
      int8_t last_rssi = (int8_t)radio_driver.getLastRSSI();
      int8_t last_snr = (int8_t)(radio_driver.getLastSNR() * 4); // scaled by 4 for 0.25 dB precision
      uint32_t tx_air_secs = getTotalAirTime() / 1000;
      uint32_t rx_air_secs = getReceiveAirTime() / 1000;
      memcpy(&out_frame[i], &noise_floor, 2); i += 2;
      out_frame[i++] = last_rssi;
      out_frame[i++] = last_snr;
      memcpy(&out_frame[i], &tx_air_secs, 4); i += 4;
      memcpy(&out_frame[i], &rx_air_secs, 4); i += 4;
      _serial->writeFrame(out_frame, i);
    } else if (stats_type == STATS_TYPE_PACKETS) {
      int i = 0;
      out_frame[i++] = RESP_CODE_STATS;
      out_frame[i++] = STATS_TYPE_PACKETS;
      uint32_t recv = radio_driver.getPacketsRecv();
      uint32_t sent = radio_driver.getPacketsSent();
      uint32_t n_sent_flood = getNumSentFlood();
      uint32_t n_sent_direct = getNumSentDirect();
      uint32_t n_recv_flood = getNumRecvFlood();
      uint32_t n_recv_direct = getNumRecvDirect();
      uint32_t n_recv_errors = radio_driver.getPacketsRecvErrors();
      memcpy(&out_frame[i], &recv, 4); i += 4;
      memcpy(&out_frame[i], &sent, 4); i += 4;
      memcpy(&out_frame[i], &n_sent_flood, 4); i += 4;
      memcpy(&out_frame[i], &n_sent_direct, 4); i += 4;
      memcpy(&out_frame[i], &n_recv_flood, 4); i += 4;
      memcpy(&out_frame[i], &n_recv_direct, 4); i += 4;
      memcpy(&out_frame[i], &n_recv_errors, 4); i += 4;
      _serial->writeFrame(out_frame, i);
    } else {
      writeErrFrame(ERR_CODE_ILLEGAL_ARG); // invalid stats sub-type
    }
  } else if (cmd_frame[0] == CMD_FACTORY_RESET && len == 6 &&
             companion::FrameReader(cmd_frame, len).equalsAt(1, "reset", 5)) {
    const uint8_t failures = _store->formatFileSystemDetailed();
    if (failures == STORAGE_FORMAT_OK) {
      // Successful reset deliberately ends the old authenticated session.  The
      // historical code tried to queue OK after disable, so clients already
      // use disconnect/reboot as completion and no wire contract is changed.
      if (_serial) _serial->disable();
      board.reboot();  // doesn't return
    } else {
      MESH_DEBUG_PRINTLN("Factory reset incomplete, failure mask=%u", failures);
      storage_recovery_required = true;
      uint8_t error_frame[2] = {RESP_CODE_ERR, ERR_CODE_FILE_IO_ERROR};
      storage_recovery_error_pending =
          !_serial || _serial->writeFrame(error_frame, sizeof(error_frame)) !=
                          sizeof(error_frame);
#ifdef DISPLAY_CLASS
      if (_ui) {
        _ui->storageRecoveryRequired(StorageRecoveryReason::factoryResetFailed);
      }
#endif
    }
  } else if (cmd_frame[0] == CMD_SET_FLOOD_SCOPE_KEY && len >= 2 && cmd_frame[1] == 0) {
    if (len >= 2 + 16) {
      memcpy(send_scope.key, &cmd_frame[2], sizeof(send_scope.key));  // set scope override TransportKey
    } else {
      memset(send_scope.key, 0, sizeof(send_scope.key));  // reset scope override
    }
    send_unscoped = false;
    writeOKFrame();
  } else if (cmd_frame[0] == CMD_SET_FLOOD_SCOPE_KEY && len >= 2 && cmd_frame[1] == 1) {  // ver 12+
    send_unscoped = true;
    writeOKFrame();
  } else if (cmd_frame[0] == CMD_SET_DEFAULT_FLOOD_SCOPE && len >= 1) {
    const NodePrefs before = _prefs;
    if (len >= 1+31+16) {
      size_t n = 0;
      companion::FrameReader frame(cmd_frame, len);
      if (frame.boundedCStringLength(1, 31, n) && n > 0 && n < 31) {
        memcpy(_prefs.default_scope_name, &cmd_frame[1], n);
        _prefs.default_scope_name[n] = 0;
        memcpy(_prefs.default_scope_key, &cmd_frame[1+31], 16);
        if (commitPrefsOrRollback(before)) writeOKFrame();
        else writeErrFrame(ERR_CODE_FILE_IO_ERROR);
      } else {
        writeErrFrame(ERR_CODE_ILLEGAL_ARG);
      }
    } else {
      memset(_prefs.default_scope_name, 0, sizeof(_prefs.default_scope_name));  // set default scope to null
      memset(_prefs.default_scope_key, 0, sizeof(_prefs.default_scope_key));
      if (commitPrefsOrRollback(before)) writeOKFrame();
      else writeErrFrame(ERR_CODE_FILE_IO_ERROR);
    }
  } else if (cmd_frame[0] == CMD_GET_DEFAULT_FLOOD_SCOPE) {
    out_frame[0] = RESP_CODE_DEFAULT_FLOOD_SCOPE;
    if (strlen(_prefs.default_scope_name) > 0) {
      memcpy(&out_frame[1], _prefs.default_scope_name, 31);
      memcpy(&out_frame[1+31], _prefs.default_scope_key, 16);
      _serial->writeFrame(out_frame, 1+31+16);
    } else {
      _serial->writeFrame(out_frame, 1);   // no name or key means null
    }
  } else if (cmd_frame[0] == CMD_SEND_CONTROL_DATA && len >= 2 && (cmd_frame[1] & 0x80) != 0) {
    auto resp = createControlData(&cmd_frame[1], len - 1);
    if (resp) {
      sendZeroHop(resp);
      writeOKFrame();
    } else {
      writeErrFrame(ERR_CODE_TABLE_FULL);
    }
  } else if (cmd_frame[0] == CMD_SET_AUTOADD_CONFIG && len >= 2) {
    const NodePrefs before = _prefs;
    _prefs.autoadd_config = cmd_frame[1];
    if (len >= 3) {
      _prefs.autoadd_max_hops = min(cmd_frame[2], (uint8_t)64);
    }
    if (commitPrefsOrRollback(before)) writeOKFrame();
    else writeErrFrame(ERR_CODE_FILE_IO_ERROR);
  } else if (cmd_frame[0] == CMD_GET_AUTOADD_CONFIG) {
    int i = 0;
    out_frame[i++] = RESP_CODE_AUTOADD_CONFIG;
    out_frame[i++] = _prefs.autoadd_config;
    out_frame[i++] = _prefs.autoadd_max_hops;
    _serial->writeFrame(out_frame, i);
  } else if (cmd_frame[0] == CMD_GET_ALLOWED_REPEAT_FREQ) {
    int i = 0;
    out_frame[i++] = RESP_ALLOWED_REPEAT_FREQ;
    for (int k = 0; k < sizeof(repeat_freq_ranges)/sizeof(repeat_freq_ranges[0]) && i + 8 < sizeof(out_frame); k++) {
      auto r = &repeat_freq_ranges[k];
      memcpy(&out_frame[i], &r->lower_freq, 4); i += 4;
      memcpy(&out_frame[i], &r->upper_freq, 4); i += 4;
    }
    _serial->writeFrame(out_frame, i);
  } else if (cmd_frame[0] == CMD_SEND_RAW_PACKET && len >= 4) {
    auto pkt = obtainNewPacket();
    if (pkt) {
      uint8_t priority = cmd_frame[1];
      if (tryParsePacket(pkt, &cmd_frame[2], len - 2)) {
        sendPacket(pkt, priority, 0);
        writeOKFrame();
      } else {
        releasePacket(pkt);
        writeErrFrame(ERR_CODE_ILLEGAL_ARG);
      }
    } else {
      writeErrFrame(ERR_CODE_TABLE_FULL);
    }
  } else {
    writeErrFrame(ERR_CODE_UNSUPPORTED_CMD);
    MESH_DEBUG_PRINTLN("ERROR: unknown command: %02X", cmd_frame[0]);
  }
}

static bool save_filter(const ContactInfo& c) {
  return c.type != ADV_TYPE_NONE;   // don't save the transient/anon entries
}

bool MyMesh::saveContacts() {
  const bool saved = _store->saveContacts(this, save_filter);
  if (saved) {
    dirty_contacts.clear();
    contacts_save_response_gate.clear();
  }
  return saved;
}

void MyMesh::enterCLIRescue() {
#if defined(SMARTUI_CONNECTION_SELECTOR) && SMARTUI_CONNECTION_SELECTOR
  // Physical long-press during the startup window is a deliberate, headless
  // escape from the framed USB companion protocol. Never inject text into an
  // active binary session or erase settings to regain the service console.
  if (connection_controller.status().selected == CompanionMode::USB) {
    if (connection_controller.setMode(CompanionMode::BLE)) {
      cli_command[0] = 0;
    }
    // A rejected save must retain USB ownership and must not enter legacy CLI.
    // UITask reports success/failure from the controller's actual status.
    return;
  }
#endif
  _cli_rescue = true;
  cli_command[0] = 0;
  Serial.println("========= CLI Rescue =========");
}

void MyMesh::checkCLIRescueCmd() {
  int len = strlen(cli_command);
  while (Serial.available() && len < sizeof(cli_command)-1) {
    char c = Serial.read();
    if (c != '\n') {
      cli_command[len++] = c;
      cli_command[len] = 0;
    }
    Serial.print(c);  // echo
  }
  if (len == sizeof(cli_command)-1) {  // command buffer full
    cli_command[sizeof(cli_command)-1] = '\r';
  }

  if (len > 0 && cli_command[len - 1] == '\r') {  // received complete line
    cli_command[len - 1] = 0;  // replace newline with C string null terminator

    if (memcmp(cli_command, "set ", 4) == 0) {
      const char* config = &cli_command[4];
      if (memcmp(config, "pin ", 4) == 0) {
        const uint32_t old_pin = _prefs.ble_pin;
        _prefs.ble_pin = atoi(&config[4]);
        if (savePrefs()) {
          Serial.printf("  > pin is now %06d\n", _prefs.ble_pin);
        } else {
          _prefs.ble_pin = old_pin;
          Serial.println("  Error: unable to save pin");
        }
      } else {
        Serial.printf("  Error: unknown config: %s\n", config);
      }
    } else if (strcmp(cli_command, "rebuild") == 0) {
      bool success = _store->formatFileSystem();
      if (success) {
        const bool identity_saved = _store->saveMainIdentity(self_id);
        const bool prefs_saved = savePrefs();
        const bool contacts_saved = saveContacts();
        const bool channels_saved = saveChannels();
        if (identity_saved && prefs_saved && contacts_saved && channels_saved) {
          Serial.println("  > erase and rebuild done");
        } else {
          Serial.println("  Error: erase succeeded but rebuild is incomplete");
        }
      } else {
        Serial.println("  Error: erase failed");
      }
    } else if (strcmp(cli_command, "erase") == 0) {
      bool success = _store->formatFileSystem();
      if (success) {
        Serial.println("  > erase done");
      } else {
        Serial.println("  Error: erase failed");
      }
    } else if (memcmp(cli_command, "ls", 2) == 0) {

      // get path from command e.g: "ls /adafruit"
      const char *path = &cli_command[3];

      bool is_fs2 = false;
      if (memcmp(path, "UserData/", 9) == 0) {
        path += 8; // skip "UserData"
      } else if (memcmp(path, "ExtraFS/", 8) == 0) {
        path += 7; // skip "ExtraFS"
        is_fs2 = true;
      }
      Serial.printf("Listing files in %s\n", path);

      // log each file and directory
      File root = _store->openRead(path);
      if (is_fs2 == false) {
        if (root) {
          File file = root.openNextFile();
          while (file) {
            if (file.isDirectory()) {
              Serial.printf("[dir]  UserData%s/%s\n", path, file.name());
            } else {
              Serial.printf("[file] UserData%s/%s (%d bytes)\n", path, file.name(), file.size());
            }
            // move to next file
            file = root.openNextFile();
          }
          root.close();
        }
      }

      if (is_fs2 == true || strlen(path) == 0 || strcmp(path, "/") == 0) {
        if (_store->getSecondaryFS() != nullptr) {
          File root2 = _store->openRead(_store->getSecondaryFS(), path);
          File file = root2.openNextFile();
          while (file) {
            if (file.isDirectory()) {
              Serial.printf("[dir]  ExtraFS%s/%s\n", path, file.name());
            } else {
              Serial.printf("[file] ExtraFS%s/%s (%d bytes)\n", path, file.name(), file.size());
            }
            // move to next file
            file = root2.openNextFile();
          }
          root2.close();
        }
      }
    } else if (memcmp(cli_command, "cat", 3) == 0) {

      // get path from command e.g: "cat /contacts3"
      const char *path = &cli_command[4];

      bool is_fs2 = false;
      if (memcmp(path, "UserData/", 9) == 0) {
        path += 8; // skip "UserData"
      } else if (memcmp(path, "ExtraFS/", 8) == 0) {
        path += 7; // skip "ExtraFS"
        is_fs2 = true;
      } else {
        Serial.println("Invalid path provided, must start with UserData/ or ExtraFS/");
        cli_command[0] = 0;
        return;
      }

      // log file content as hex
      File file = _store->openRead(path);
      if (is_fs2 == true) {
        file = _store->openRead(_store->getSecondaryFS(), path);
      }
      if(file){

        // get file content
        int file_size = file.available();
        uint8_t buffer[file_size];
        file.read(buffer, file_size);

        // print hex
        mesh::Utils::printHex(Serial, buffer, file_size);
        Serial.print("\n");

        file.close();

      }

    } else if (memcmp(cli_command, "rm ", 3) == 0) {
      // get path from command e.g: "rm /adv_blobs"
      const char *path = &cli_command[3];
      MESH_DEBUG_PRINTLN("Removing file: %s", path);
      // ensure path is not empty, or root dir
      if(!path || strlen(path) == 0 || strcmp(path, "/") == 0){
        Serial.println("Invalid path provided");
      } else {
      bool is_fs2 = false;
      if (memcmp(path, "UserData/", 9) == 0) {
        path += 8; // skip "UserData"
      } else if (memcmp(path, "ExtraFS/", 8) == 0) {
        path += 7; // skip "ExtraFS"
        is_fs2 = true;
      }

        // remove file
        bool removed;
        if (is_fs2) {
          MESH_DEBUG_PRINTLN("Removing file from ExtraFS: %s", path);
          removed = _store->removeFile(_store->getSecondaryFS(), path);
        } else {
          MESH_DEBUG_PRINTLN("Removing file from UserData: %s", path);
          removed = _store->removeFile(path);
        }
        if(removed){
          Serial.println("File removed");
        } else {
          Serial.println("Failed to remove file");
        }

      }

    } else if (strcmp(cli_command, "reboot") == 0) {
      board.reboot();  // doesn't return
    } else {
      Serial.println("  Error: unknown command");
    }

    cli_command[0] = 0;  // reset command buffer
  }
}

void MyMesh::checkSerialInterface() {
#if SMARTUI_CONNECTION_SELECTOR
  uint32_t generation = _serial->sessionGeneration();
  if (generation != last_local_session_generation) {
    resetLocalAppSession();
    last_local_session_generation = generation;
  }
#endif
  // The receive buffer is persistent storage. Clear it before every transport
  // read so an incomplete frame can never inherit authentication tokens or
  // fields from the preceding command.
  memset(cmd_frame, 0, sizeof(cmd_frame));
  size_t len = _serial->checkRecvFrame(cmd_frame);
#if SMARTUI_CONNECTION_SELECTOR
  // USB can establish its application session while parsing this first frame;
  // Wi-Fi can close an old session while servicing the socket. Reset metadata
  // before dispatch so no pending result is attributed to a different client.
  generation = _serial->sessionGeneration();
  if (generation != last_local_session_generation) {
    resetLocalAppSession();
    last_local_session_generation = generation;
  }
#endif
  if (len > 0) {
    handleCmdFrame(len);
  } else if (_iter_start_pending && !_serial->isWriteBusy()) {
    tryStartContactSync();
  } else if (_iter_started && !_serial->isWriteBusy()) {
    // isWriteBusy is only a hint. Commit the cursor after acceptance, never
    // after a rejected write. A filtered-out record needs no transport slot.
    ContactsIterator next = _iter;
    ContactInfo contact;
    if (_iter_remaining && next.hasNext(this, contact)) {
      // RTC timestamps have one-second resolution. Replaying the boundary
      // (including zero for a full scan) is necessary for same-second edits.
      if (contact.lastmod >= _iter_filter_since) {
        if (!writeContactRespFrame(RESP_CODE_CONTACT, contact)) return;
        if (contact.lastmod > _most_recent_lastmod) {
          _most_recent_lastmod = contact.lastmod;
        }
      }
      _iter = next;
      --_iter_remaining;
    } else {
      // A late update to an already-scanned contact can precede the last
      // row's timestamp. Never advance the next delta beyond scan start.
      uint32_t cursor = _most_recent_lastmod;
      if (cursor > _iter_start_time) cursor = _iter_start_time;
      if (getRTCClock()->getCurrentTime() < _iter_start_time) cursor = 0;
      out_frame[0] = RESP_CODE_END_OF_CONTACTS;
      memcpy(&out_frame[1], &cursor, 4);
      if (_serial->writeFrame(out_frame, 5) == 5) _iter_started = false;
    }
  }
}

bool MyMesh::supportsPeriodicAgcReset() const {
#if defined(USE_SX1262) && defined(WRAPPER_CLASS)
  return radio_driver.supportsAgcMaintenance();
#else
  return false;
#endif
}

void MyMesh::logTxFail(mesh::Packet* packet, int) {
  finishOutbound(packet, false);
}

void MyMesh::logTx(mesh::Packet* packet, int len) {
  finishOutbound(packet, true);
  // This hook runs after actual TX completion, not when a message is merely
  // queued. Protect long routes and replies even after a TX-budget delay.
  const uint32_t airtime = _radio->getEstAirtimeFor(MAX_TRANS_UNIT);
  uint32_t reply_ms = packet->isRouteFlood()
      ? calcFloodTimeoutMillisFor(airtime)
      : calcDirectTimeoutMillisFor(airtime, packet->path_len);
  // Trace routes live in the payload; sendDirect() clears their path_len.
  // Do not mask the hop count to six bits here: a 64-hop trace is not zero hops.
  if (packet->getPayloadType() == PAYLOAD_TYPE_TRACE && packet->payload_len >= 9) {
    const uint8_t hash_size = 1U << (packet->payload[8] & 3U);
    const uint32_t trace_hops = (packet->payload_len - 9U) / hash_size;
    const uint32_t trace_reply_ms = SEND_TIMEOUT_BASE_MILLIS +
        ((airtime * DIRECT_SEND_PERHOP_FACTOR + DIRECT_SEND_PERHOP_EXTRA_MILLIS) *
         (trace_hops + 1U));
    if (trace_reply_ms > reply_ms) reply_ms = trace_reply_ms;
  }
  if (reply_ms < 5000U) reply_ms = 5000U;
  periodic_agc.deferForReply(static_cast<uint32_t>(_ms->getMillis()), reply_ms);
  (void)len;
}

void MyMesh::servicePeriodicAgcReset(bool allow_start) {
#if defined(USE_SX1262) && defined(WRAPPER_CLASS)
  const uint32_t now = static_cast<uint32_t>(_ms->getMillis());
  const bool enabled = _prefs.agc_reset_enabled == 1 &&
      supportsPeriodicAgcReset() && !storage_recovery_required && !_cli_rescue;
  periodic_agc.setEnabled(enabled, now);
  if (!enabled) {
    radio_driver.cancelAgcMaintenance();
    return;
  }
  if (!allow_start || radio_driver.isAgcMaintenanceActive()) return;
  const bool traffic_pending = _mgr->getOutboundTotal() > 0 ||
      link_test.active || !radio_driver.isInRecvMode();
  if (periodic_agc.ready(now, traffic_pending) &&
      radio_driver.requestAgcMaintenance()) {
    periodic_agc.attempted(now);
  }
#else
  (void)allow_start;
#endif
}

void MyMesh::loop() {
  // Observe an OFF toggle before the driver's next maintenance step.
  servicePeriodicAgcReset(false);
  (void)networkStatusSeconds();  // Advance through millis() wraps even on a quiet node.
#if SMARTUI_CONNECTION_SELECTOR
  if (_serial) {
    const uint32_t generation = _serial->sessionGeneration();
    if (generation != last_local_session_generation) {
      resetLocalAppSession();
      last_local_session_generation = generation;
    }
  }
#endif
  if (storage_recovery_required) {
    // Do not resume mesh/storage activity after a potentially partial erase.
    // Keep pumping the transport so the initiating client can receive the
    // explicit failure response; discard any later commands in this state.
    if (_serial) {
      memset(cmd_frame, 0, sizeof(cmd_frame));
      _serial->checkRecvFrame(cmd_frame);
      if (storage_recovery_error_pending) {
        const uint8_t error_frame[2] = {RESP_CODE_ERR, ERR_CODE_FILE_IO_ERROR};
        if (_serial->writeFrame(error_frame, sizeof(error_frame)) ==
            sizeof(error_frame)) {
          storage_recovery_error_pending = false;
        }
      }
    }
    return;
  }

  BaseChatMesh::loop();
  serviceAckNotifications();
  sampleChannelBusy();

  if (_cli_rescue) {
    checkCLIRescueCmd();
  } else {
    checkSerialInterface();
  }
  if (storage_recovery_required) return;

  // A future deadline is not immediate work and must not prevent idle sleep.
  const uint32_t storage_now = (uint32_t)_ms->getMillis();
  if (dirty_contacts.due(storage_now, (uint32_t)MAX_DIRTY_CONTACTS_AGE) &&
      contacts_save_response_gate.allowsSave(
          storage_now, _serial && _serial->hasPendingTx(),
          _serial ? _serial->sessionGeneration() : 0,
          (uint32_t)CONTACTS_RESPONSE_DRAIN_LIMIT)) {
    if (saveContacts()) {
      dirty_contacts.clear();
    } else {
      MESH_DEBUG_PRINTLN("ERROR: contacts save failed; retry scheduled");
      // Back off persistent flash failures without discarding pending changes.
      // A slow failed write must not consume its own retry delay.
      dirty_contacts.retryFrom((uint32_t)_ms->getMillis(),
                               (uint32_t)LAZY_CONTACTS_WRITE_DELAY,
                               (uint32_t)MAX_CONTACTS_WRITE_RETRY_DELAY);
    }
  }

  if (next_auto_advert && millisHasNowPassed(next_auto_advert)) {
    if (!advert()) MESH_DEBUG_PRINTLN("ERROR: auto advert failed");
    updateAutoAdvertTimer();
  }

  servicePeriodicAgcReset(true);

#ifdef DISPLAY_CLASS
  if (_ui) _ui->setHasConnection(_serial->isConnected());
#endif
}

void MyMesh::sampleChannelBusy() {
  static const uint32_t SAMPLE_INTERVAL_MS = 100;
  const uint32_t now = millis();
  if (!companion::channelBusySampleDue(now, channel_busy_sample_ms, SAMPLE_INTERVAL_MS)) return;
  const uint32_t previous = channel_busy_sample_ms;
  channel_busy_sample_ms = now;
  const uint32_t elapsed = static_cast<uint32_t>(now - previous);
  if (previous == 0 || elapsed > SAMPLE_INTERVAL_MS * 2U) return;
  channel_busy_ms += companion::channelBusyElapsedToAccount(
      now, previous, SAMPLE_INTERVAL_MS, _radio->isReceiving());
}

mesh::Packet* MyMesh::createAdvertWithShareableLocation() {
  double lat, lon, alt;
  if (_prefs.advert_loc_policy == ADVERT_LOC_NONE || !getShareableLocation(lat, lon, alt)) {
    return createSelfAdvert(_prefs.node_name);
  }
  return createSelfAdvert(_prefs.node_name, lat, lon);
}

bool MyMesh::advert() {
  mesh::Packet* pkt = createAdvertWithShareableLocation();
  if (pkt) {
    sendZeroHop(pkt);
    return true;
  } else {
    return false;
  }
}

const char* MyMesh::getQuickReplyOverride(uint8_t slot) const {
  return slot < SMARTUI_QUICK_REPLY_COUNT ? _prefs.quick_replies[slot] : "";
}

bool MyMesh::setQuickReplyOverride(uint8_t slot, const char* text) {
  if (slot >= SMARTUI_QUICK_REPLY_COUNT || !smartui::validQuickReply(text) ||
      storage_recovery_required || _cli_rescue) return false;
  // This setter also runs inside CMD66: avoid a full NodePrefs stack copy.
  // savePrefs() refreshes coordinates, so roll those back too on failure.
  char before[sizeof(_prefs.quick_replies[slot])];
  memcpy(before, _prefs.quick_replies[slot], sizeof(before));
  const double before_lat = _prefs.node_lat;
  const double before_lon = _prefs.node_lon;
  memset(_prefs.quick_replies[slot], 0, sizeof(_prefs.quick_replies[slot]));
  memcpy(_prefs.quick_replies[slot], text, strlen(text));
  if (savePrefs()) return true;
  memcpy(_prefs.quick_replies[slot], before, sizeof(before));
  _prefs.node_lat = before_lat;
  _prefs.node_lon = before_lon;
  return false;
}

bool MyMesh::sendQuickReply(const char* text) {
  if (text == NULL || text[0] == 0) return false;
  ChannelDetails channel;
  if (!getChannel(0, channel)) return false;
  bool sent = sendGroupMessage(getRTCClock()->getCurrentTime(), channel.channel,
                               _prefs.node_name, text, strlen(text));
  if (sent) {
    char local_text[160];
    snprintf(local_text, sizeof(local_text), "%s: %s", _prefs.node_name, text);
    noteChannelChat(channel.name, NULL, local_text, 0);
  }
  return sent;
}

int MyMesh::getQuickReplyChannelCount() {
#ifdef MAX_GROUP_CHANNELS
  int count = 0;
  for (uint8_t i = 0; i < MAX_GROUP_CHANNELS; i++) {
    ChannelDetails channel;
    if (getChannel(i, channel) && channel.name[0] != 0) count++;
  }
  return count;
#else
  return 0;
#endif
}

bool MyMesh::getQuickReplyChannel(uint16_t list_idx, uint8_t& channel_idx,
                                  ChannelDetails& channel) {
#ifdef MAX_GROUP_CHANNELS
  uint16_t seen = 0;
  for (uint8_t i = 0; i < MAX_GROUP_CHANNELS; i++) {
    ChannelDetails candidate;
    if (!getChannel(i, candidate) || candidate.name[0] == 0) continue;
    if (seen++ == list_idx) {
      channel_idx = i;
      channel = candidate;
      return true;
    }
  }
#endif
  return false;
}

int MyMesh::getQuickReplyContactCount() {
  int count = 0;
  ContactInfo contact;
  for (uint32_t i = 0; getContactByIdx(i, contact); i++) {
    // Target list intentionally excludes repeaters, rooms and sensors.
    if (contact.type == ADV_TYPE_CHAT && contact.name[0] != 0) count++;
  }
  return count;
}

bool MyMesh::getQuickReplyContact(uint16_t list_idx, ContactInfo& contact) {
  uint16_t seen = 0;
  ContactInfo candidate;
  for (uint32_t i = 0; getContactByIdx(i, candidate); i++) {
    if (candidate.type != ADV_TYPE_CHAT || candidate.name[0] == 0) continue;
    if (seen++ == list_idx) {
      contact = candidate;
      return true;
    }
  }
  return false;
}

bool MyMesh::sendQuickReplyToChannel(uint16_t list_idx, const char* text) {
  uint8_t channel_idx = 0;
  ChannelDetails channel;
  if (!getQuickReplyChannel(list_idx, channel_idx, channel)) return false;
  return sendQuickReplyToChannelId(channel_idx, text);
}

bool MyMesh::sendQuickReplyToChannelId(uint8_t channel_idx, const char* text) {
  if (text == NULL || text[0] == 0 || quick_packet ||
      quick_status != QuickReplyStatus::Idle) return false;
  ChannelDetails channel;
  if (!getChannel(channel_idx, channel) || channel.name[0] == 0) return false;
  const int queued_before = _mgr->getOutboundTotal();
  if (!sendGroupMessage(getRTCClock()->getCurrentTime(), channel.channel,
                        _prefs.node_name, text, strlen(text))) return false;
  quick_packet = submittedPacket(queued_before);
  if (!quick_packet) return false;
  quick_channel_id = channel_idx;
  memcpy(quick_channel_key, channel.channel.secret, sizeof(quick_channel_key));
  memcpy(quick_author, _prefs.node_name, sizeof(quick_author));
  for (auto& entry : expected_ack_table) entry.notify_ui = false;
  quick_delivered = false;
  return true;
}

bool MyMesh::sendQuickReplyToContact(uint16_t list_idx, const char* text) {
  ContactInfo contact_copy;
  if (!getQuickReplyContact(list_idx, contact_copy)) return false;
  return sendQuickReplyToContactPubKey(contact_copy.id.pub_key, text);
}

bool MyMesh::sendQuickReplyToContactPubKey(const uint8_t pub_key[PUB_KEY_SIZE], const char* text) {
  if (pub_key == NULL || text == NULL || text[0] == 0 || quick_packet ||
      quick_status != QuickReplyStatus::Idle) return false;
  ContactInfo* recipient = lookupContactByPubKey(pub_key, PUB_KEY_SIZE);
  if (recipient == NULL || recipient->type != ADV_TYPE_CHAT) return false;
  const int slot = findAckSlot();
  if (slot < 0) return false;
  const int queued_before = _mgr->getOutboundTotal();
  uint32_t expected_ack = 0;
  uint32_t est_timeout = 0;
  int result = sendMessage(*recipient, getRTCClock()->getCurrentTimeUnique(), 0,
                           text, expected_ack, est_timeout);
  mesh::Packet* packet = submittedPacket(queued_before);
  if (result == MSG_SEND_FAILED || !packet) return false;
  recordExpectedAck(slot, expected_ack, recipient->id.pub_key, packet);
  quick_packet = packet;
  quick_channel_id = 0xff;
  quick_delivered = false;
  // A late ACK for an older message must not confirm the current UI draft.
  for (auto& entry : expected_ack_table) entry.notify_ui = false;
  expected_ack_table[slot].notify_ui = true;
  return true;
}

MyMesh::QuickReplyStatus MyMesh::takeQuickReplyStatus(const char* queued_text) {
  const QuickReplyStatus status = quick_status;
  quick_status = QuickReplyStatus::Idle;
  if (status == QuickReplyStatus::Idle && quick_delivered) {
    quick_delivered = false;
    return QuickReplyStatus::Delivered;
  }
  if (status == QuickReplyStatus::Sent && quick_channel_id != 0xff && queued_text) {
    // Recheck channel identity: a companion may have edited this slot
    // while the dispatcher was waiting for airtime.
    ChannelDetails channel;
    if (getChannel(quick_channel_id, channel) &&
        memcmp(channel.channel.secret, quick_channel_key, sizeof(quick_channel_key)) == 0) {
      char local_text[MAX_TEXT_LEN + 1];
      snprintf(local_text, sizeof(local_text), "%s: %s", quick_author, queued_text);
      noteChannelChat(channel.name, NULL, local_text, quick_channel_id);
    }
  }
  if (status != QuickReplyStatus::Idle) {
    quick_channel_id = 0xff;
    memset(quick_channel_key, 0, sizeof(quick_channel_key));
  }
  return status;
}

// To check if there is pending work
bool MyMesh::hasPendingWork() const {
  if (storage_recovery_required) return false;
  bool calibration_active = false;
#ifdef WRAPPER_CLASS
  const RxPowerSavingControl* rxps_control = &radio_driver;
  calibration_active = rxps_control->isRxPowerSavingCalibrationActive();
#endif
  const uint32_t storage_now = (uint32_t)_ms->getMillis();
  const bool storage_due = dirty_contacts.due(
      storage_now, (uint32_t)MAX_DIRTY_CONTACTS_AGE) &&
      !contacts_save_response_gate.waiting(
          storage_now, _serial && _serial->hasPendingTx(),
          _serial ? _serial->sessionGeneration() : 0,
          (uint32_t)CONTACTS_RESPONSE_DRAIN_LIMIT);
  return _mgr->getOutboundTotal() > 0 || storage_due || calibration_active;
}
