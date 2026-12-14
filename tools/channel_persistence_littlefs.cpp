// Host-only adapter for test_channel_persistence.py --littlefs.
// Real Adafruit littlefs 1.7, synthetic channels, simulated 128-byte blocks.
#include "channel_fixtures.h"
#include <utility>
extern "C" {
#include "lfs.h"
void* pvPortMalloc(size_t n) { return std::malloc(n); }
void vPortFree(void* p) { std::free(p); }
}
static_assert(LFS_VERSION == 0x00010007, "test the firmware's littlefs 1.7");

struct File {
  lfs_t* fs;
  lfs_file_t handle{};
  File(lfs_t* mounted, const char* path, const char* mode) : fs(mounted) {
    const bool read = mode[0] == 'r';
    const int flags = read ? LFS_O_RDONLY : (LFS_O_RDWR | LFS_O_CREAT);
    if (lfs_file_open(fs, &handle, path, flags) < 0) fs = nullptr;
    if (fs && !read) CHECK(lfs_file_seek(fs, &handle, 0, LFS_SEEK_END) >= 0);
  }
  File(const File&) = delete;
  File& operator=(const File&) = delete;
  ~File() { close(); }
  explicit operator bool() const { return fs != nullptr; }
  int size() { return lfs_file_size(fs, &handle); }
  int available() { return size() - lfs_file_tell(fs, &handle); }
  int read(uint8_t* dest, size_t n) { return lfs_file_read(fs, &handle, dest, n); }
  size_t write(const uint8_t* src, size_t n) {
    const int written = lfs_file_write(fs, &handle, src, n);
    return written < 0 ? 0 : static_cast<size_t>(written);
  }
  void flush() { CHECK(lfs_file_sync(fs, &handle) == 0); }
  void close() {
    if (fs) CHECK(lfs_file_close(fs, &handle) == 0);
    fs = nullptr;
  }
};

struct RamFS {
  Bytes disk;
  lfs_config cfg{};
  lfs_t mounted{};
  std::vector<Bytes> cuts;
  bool recording = false;

  explicit RamFS(Bytes bytes, bool format = false) : disk(std::move(bytes)) {
    cfg.context = this;
    cfg.read_size = cfg.prog_size = cfg.block_size = cfg.lookahead = 128;
    cfg.block_count = disk.size() / cfg.block_size;
    cfg.read = [](const lfs_config* c, lfs_block_t b, lfs_off_t off, void* buf, lfs_size_t n) {
      auto& self = *static_cast<RamFS*>(c->context);
      std::memcpy(buf, self.disk.data() + b * c->block_size + off, n);
      return 0;
    };
    cfg.prog = [](const lfs_config* c, lfs_block_t b, lfs_off_t off, const void* buf, lfs_size_t n) {
      return static_cast<RamFS*>(c->context)->mutate(b * c->block_size + off, buf, n);
    };
    cfg.erase = [](const lfs_config* c, lfs_block_t b) {
      return static_cast<RamFS*>(c->context)->mutate(b * c->block_size, nullptr, c->block_size);
    };
    cfg.sync = [](const lfs_config*) { return 0; };
    if (format) CHECK(lfs_format(&mounted, &cfg) == 0);
    CHECK(lfs_mount(&mounted, &cfg) == 0);
  }
  explicit RamFS(size_t kib) : RamFS(Bytes(kib * 1024, 0xff), true) {}
  RamFS(const RamFS&) = delete;
  RamFS& operator=(const RamFS&) = delete;
  ~RamFS() { CHECK(lfs_unmount(&mounted) == 0); }

  // Each saved image will be mounted with fresh state on both filesystems.
  // No handle, cache, or partially written RAM data survives the cut.
  int mutate(size_t offset, const void* buf, size_t n) {
    CHECK(offset + n <= disk.size());
    if (recording) cuts.push_back(disk);
    auto* data = disk.data() + offset;
    if (buf) std::memcpy(data, buf, n / 2);
    else std::memset(data, 0xff, n / 2);
    if (recording) cuts.push_back(disk);
    if (buf) std::memcpy(data + n / 2, static_cast<const uint8_t*>(buf) + n / 2, n - n / 2);
    else std::memset(data + n / 2, 0xff, n - n / 2);
    if (recording) cuts.push_back(disk);
    return 0;
  }
  bool exists(const char* path) {
    lfs_info info{};
    return lfs_stat(&mounted, path, &info) == 0;
  }
  bool remove(const char* path) { return lfs_remove(&mounted, path) == 0; }
  bool rename(const char* a, const char* b) { return lfs_rename(&mounted, a, b) == 0; }
  File open(const char* path, const char* mode) { return File(&mounted, path, mode); }
  void put(const char* path, const Bytes& bytes) {
    CHECK(!exists(path));
    File f = open(path, FILE_O_WRITE);
    CHECK(f && f.write(bytes.data(), bytes.size()) == bytes.size());
    f.flush();
  }
  Bytes get(const char* path) {
    File f = open(path, FILE_O_READ);
    CHECK(f && f.size() >= 0);
    Bytes bytes(static_cast<size_t>(f.size()));
    CHECK(f.read(bytes.data(), bytes.size()) == f.size());
    return bytes;
  }
};

#include "channel_store.inc"

static Bytes contacts(unsigned generation) {
  Bytes bytes(200 * 152);
  for (unsigned i = 0; i < 200; ++i) {
    uint8_t* p = bytes.data() + i * 152;
    p[0] = i + 1;
    std::snprintf(reinterpret_cast<char*>(p + 32), 32, "node%u-%u", i, generation);
    p[64] = 1;
    p[71] = 0xff;
  }
  return bytes;
}

int main() {
  const auto stale = serialize(slots(40, 1));
  const auto current = serialize(slots(40, 2));
  auto edit = slots(40, 3);
  const auto next = serialize(edit);
  const auto legacy = serialize(slots(40, 4));
  const auto book = contacts(2), prior = contacts(1);
  const Bytes adverts(18000, 0xa5);
  {
    // Contact publication uses .tmp rather than .next. Mount the actual
    // disk after rotating a full book while an older InternalFS copy exists.
    RamFS old_fs(28), active(100);
    Bytes old_book(prior.begin(), prior.begin() + 152);
    old_fs.put("/contacts3", old_book);
    active.put("/contacts3", book);
    active.put("/contacts3.tmp", contacts(3));
    CHECK(active.rename("/contacts3", "/contacts3.bak"));
    RamFS primary(old_fs.disk), reboot(active.disk);
    DataStore store{&primary, &reboot};
    store.migrateToSecondaryFS();
    CHECK(!reboot.exists("/contacts3") && primary.get("/contacts3") == old_book);
    CHECK(reboot.get("/contacts3.bak") == book && reboot.get("/contacts3.tmp") == contacts(3));
    CHECK(chooseContactCandidate(&reboot, "/contacts3", "/contacts3.tmp", "/contacts3.bak")
          == mesh::storage::RecoveryCandidate::BACKUP);
    std::puts("LittleFS 1.7 RAM: full contact backup wins over stale InternalFS on remount");
  }
  RamFS extra(100);
  extra.put("/contacts3", book);
  extra.put("/contacts3.bak", prior);
  extra.put("/adv_blobs", adverts);
  extra.put(PRIMARY, current);
  extra.put(BACKUP, serialize(slots(40, 5)));
  extra.put(LEGACY, legacy);
  extra.put(STAGE, serialize(slots(40, 6)));

  RamFS internal(28);
  const Bytes empty = internal.disk;
  internal.put(PRIMARY, stale);
  DataStore running{&internal, &extra};
  running.migrateToSecondaryFS();
  DataStoreHost host;
  running.loadChannels(&host);
  CHECK(serialize(host) == current);
  CHECK(internal.get(PRIMARY) == stale);
  extra.recording = true;
  CHECK(running.saveChannels(&edit));
  extra.recording = false;
  CHECK(extra.get(PRIMARY) == next);
  CHECK(extra.get(BACKUP) == current && !extra.exists(STAGE));

  for (bool conflict : {false, true}) {
    unsigned old_count = 0, new_count = 0, rotations = 0;
    for (const Bytes& image : extra.cuts) {
      RamFS primary(conflict ? internal.disk : empty);
      RamFS reboot(image);
      const bool rotated = !reboot.exists(PRIMARY) && reboot.exists(BACKUP)
          && reboot.get(BACKUP) == current && reboot.exists(STAGE) && reboot.get(STAGE) == next;
      DataStore store{&primary, &reboot};
      store.migrateToSecondaryFS();
      DataStoreHost restored;
      store.loadChannels(&restored);
      const auto recovered = serialize(restored);
      CHECK(recovered == current || recovered == next);
      if (recovered == current) ++old_count;
      else ++new_count;
      if (conflict) CHECK(primary.get(PRIMARY) == stale);
      CHECK(reboot.get("/contacts3") == book && reboot.get("/contacts3.bak") == prior);
      CHECK(reboot.get("/adv_blobs") == adverts && reboot.get(LEGACY) == legacy);
      if (rotated) {
        CHECK(recovered == current && !reboot.exists(PRIMARY));
        // A subsequent normal edit must still publish, retaining the backup.
        if (++rotations == 1) {
          CHECK(store.saveChannels(&edit));
          RamFS after(reboot.disk);
          DataStore retry{&primary, &after};
          retry.migrateToSecondaryFS();
          CHECK(load(retry) == next && after.get(BACKUP) == current);
          CHECK(after.get(LEGACY) == legacy && after.get("/adv_blobs") == adverts);
        }
      }
    }
    CHECK(rotations && old_count && new_count);
    std::printf("LittleFS 1.7 RAM 28+100 KiB, conflict=%u: %zu cut remounts, "
                "prior=%u new=%u rotation-gap=%u\n", unsigned(conflict), extra.cuts.size(),
                old_count, new_count, rotations);
  }
}
