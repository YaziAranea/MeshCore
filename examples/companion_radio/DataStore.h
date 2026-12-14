#pragma once

#include <helpers/IdentityStore.h>
#include <helpers/ContactInfo.h>
#include <helpers/ChannelDetails.h>
#include <helpers/CompanionNodePrefs.h>

class DataStoreHost {
public:
  virtual bool onContactLoaded(const ContactInfo& contact) =0;
  virtual bool getContactForSave(uint32_t idx, ContactInfo& contact) =0;
  virtual bool onChannelLoaded(uint8_t channel_idx, const ChannelDetails& ch) =0;
  virtual bool getChannelForSave(uint8_t channel_idx, ChannelDetails& ch) =0;
};

enum StorageFormatFailure : uint8_t {
  STORAGE_FORMAT_OK = 0,
  STORAGE_FORMAT_PRIMARY_FAILED = 1 << 0,
  STORAGE_FORMAT_SECONDARY_FAILED = 1 << 1,
  STORAGE_FORMAT_PLATFORM_STATE_FAILED = 1 << 2
};

enum class PrefsSaveError : uint8_t {
  NONE = 0,
  NO_MEMORY,
  SCRATCH_REMOVE,
  SCRATCH_OPEN,
  WRITE,
  VERIFY_OPEN,
  VERIFY_PARSE,
  VERIFY_CONTENT,
  COMMIT,
};

class DataStore {
  FILESYSTEM* _fs;
  FILESYSTEM* _fsExtra;
  mesh::RTCClock* _clock;
  IdentityStore identity_store;
  PrefsSaveError _prefs_save_error = PrefsSaveError::NONE;
  bool _channels_ready = true;
  bool _contacts_limit_ready = true;
  uint32_t _contacts_limit_crc = 0;
  bool _contacts_limit_crc_pending = false;

  bool loadPrefsInt(const char *filename, NodePrefs& prefs);
#if defined(NRF52_PLATFORM) || defined(STM32_PLATFORM)
  void checkAdvBlobFile();
#endif

public:
  DataStore(FILESYSTEM& fs, mesh::RTCClock& clock);
  DataStore(FILESYSTEM& fs, FILESYSTEM& fsExtra, mesh::RTCClock& clock);
  void begin();
  bool formatFileSystem();
  uint8_t formatFileSystemDetailed();
  FILESYSTEM* getPrimaryFS() const { return _fs; }
  FILESYSTEM* getSecondaryFS() const { return _fsExtra; }
  bool loadMainIdentity(mesh::LocalIdentity &identity);
  bool saveMainIdentity(const mesh::LocalIdentity &identity);
  void loadPrefs(NodePrefs& prefs);
  bool savePrefs(NodePrefs& prefs);
  PrefsSaveError getPrefsSaveError() const { return _prefs_save_error; }
  void loadContacts(DataStoreHost* host);
  bool saveContacts(DataStoreHost* host, bool (*filter)(const ContactInfo& c) = NULL);
  void loadChannels(DataStoreHost* host);
  bool saveChannels(DataStoreHost* host);
  void migrateToSecondaryFS();
  uint8_t getBlobByKey(const uint8_t key[], int key_len, uint8_t dest_buf[]);
  bool putBlobByKey(const uint8_t key[], int key_len, const uint8_t src_buf[], uint8_t len);
  bool deleteBlobByKey(const uint8_t key[], int key_len);
  File openRead(const char* filename);
  File openRead(FILESYSTEM* fs, const char* filename);
  bool removeFile(const char* filename);
  bool removeFile(FILESYSTEM* fs, const char* filename);
  uint32_t getStorageUsedKb() const;
  uint32_t getStorageTotalKb() const;
  IdentityLoadStatus loadMainIdentityStatus(mesh::LocalIdentity &identity);

private:
  FILESYSTEM* _getContactsChannelsFS() const { if (_fsExtra) return _fsExtra; return _fs;};
};
