#!/usr/bin/env python3
"""Power-cut and I/O regression tests for the production channel store.

Compiles the actual DataStore functions against an in-memory file system.
Both ESP32 and nRF52 open/write paths run without attached devices.
--littlefs additionally remounts Adafruit littlefs 1.7 RAM images after cuts.
"""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def definition(source, signature):
    start = source.index(signature)
    first = source.index("{", start)
    depth = 0
    for i in range(first, len(source)):
        depth += (source[i] == "{") - (source[i] == "}")
        if depth == 0:
            return source[start:i + 1]
    raise ValueError(signature)


def production():
    source = (ROOT / "examples/companion_radio/DataStore.cpp").read_text(encoding="utf-8")
    names = ("static bool makeSiblingPath(", "static bool prepareScratch(", "static File openScratch(",
             "static File openStorageRead(", "static bool digestFile(", "static bool filesMatch(",
             "static bool commitScratch(", "static bool fixedRecordFileValid(",
             "static bool encodedPathLenValid(", "static bool contactRecordFileValid(",
             "static mesh::storage::RecoveryCandidate chooseContactCandidate(",
             "static bool channelRecordFileValid(", "static mesh::storage::RecoveryCandidate chooseChannelCandidate(",
             "static const char* candidatePath(", "static bool copyFileTransactional(",
             "File DataStore::openRead(FILESYSTEM* fs, const char* filename)",
             "void DataStore::loadChannels(", "bool DataStore::saveChannels(",
             "void DataStore::migrateToSecondaryFS(")
    structs = ["struct FileDigest"]
    if "struct ChannelFiles {" in source:
        structs.append("struct ChannelFiles")
        if "struct ChannelSnapshot {" in source:
            structs.append("struct ChannelSnapshot")
            names = tuple(n for n in names if n != "static const char* candidatePath(")
    return "\n".join(definition(source, name) + ";" for name in structs) + "\n" + "\n".join(
        definition(source, name) for name in names)


HARNESS = r'''
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <new>
#define MAX_GROUP_CHANNELS 40
#define OUT_PATH_UNKNOWN 0xff
#define MAX_PATH_SIZE 64
#define ADV_TYPE_CHAT 1
#define ADV_TYPE_SENSOR 4
#include <string>
#include <vector>
#include "helpers/StorageTransaction.h"
#define FILE_O_READ "r"
#define FILE_O_WRITE "a"
#define MESH_DEBUG_PRINTLN(...) do {} while (false)

using Bytes = std::vector<uint8_t>;
static constexpr char PRIMARY[] = "/channels2";
static constexpr char BACKUP[] = "/channels2.bak";
static constexpr char LEGACY[] = "/channels2.tmp";
static constexpr char STAGE[] = "/channels2.next";
static unsigned checks = 0;
#define CHECK(expr) do { \
  if (!(expr)) { std::fprintf(stderr,"line %d: %s\n", __LINE__, #expr); std::abort(); } \
  ++checks; \
} while (false)

struct PowerCut {};
struct File;
struct FakeFS {
  std::map<std::string, Bytes> files;
  std::string read_failure;
  unsigned primary_reads = 0;
  unsigned fail_on_read = 0;
  size_t fail_at_offset = 0;
  std::string open_failure;
  bool rename_failure = false, flip_on_flush = false, short_write = false;
  unsigned mutations = 0, fail_at = 0;
  void afterMutation() { if (++mutations == fail_at) throw PowerCut{}; }
  bool exists(const char* name) const { return files.count(name) != 0; }
  bool remove(const char* name) {
    const bool removed = files.erase(name) != 0;
    afterMutation();
    return removed;
  }
  bool rename(const char* from, const char* to) {
    if ((rename_failure && std::string(from) == STAGE) || !exists(from) || exists(to)) return false;
    files[to] = files[from];
    files.erase(from);
    afterMutation();
    return true;
  }
  File open(const char* name, const char* mode, bool create = false);
};
struct File {
  FakeFS* fs = nullptr;
  std::string name;
  size_t offset = 0;
  explicit operator bool() const { return fs && fs->exists(name.c_str()); }
  size_t size() const { return fs->files.at(name).size(); }
  int available() const { return static_cast<int>(size() - offset); }
  int read(uint8_t* out, size_t count) {
    if (name == fs->read_failure) return -1;
    if (name == PRIMARY && fs->fail_on_read && fs->primary_reads == fs->fail_on_read &&
        offset == fs->fail_at_offset) return -1;
    const auto& bytes = fs->files.at(name);
    count = std::min(count, bytes.size() - offset);
    if (count) std::memcpy(out, bytes.data() + offset, count);
    offset += count;
    return static_cast<int>(count);
  }
  size_t write(const uint8_t* in, size_t count) {
    auto& bytes = fs->files.at(name);
    if (count && fs->short_write) --count;
    bytes.insert(bytes.end(), in, in + count);
    fs->afterMutation();
    return count;
  }
  void flush() {
    auto& bytes = fs->files.at(name);
    if (fs->flip_on_flush && !bytes.empty()) bytes.back() ^= 0x10;
    fs->afterMutation();
  }
  void close() {}
};
File FakeFS::open(const char* name, const char* mode, bool) {
  if (name == open_failure) return {};
  if (mode[0] == 'r' && std::string(name) == PRIMARY) ++primary_reads;
  if (mode[0] == 'w' || (mode[0] == 'a' && !exists(name))) {
    files[name].clear();
    afterMutation();
  }
  if (!exists(name)) return {};
  return {this, name, mode[0] == 'a' ? files.at(name).size() : 0};
}
#define FILESYSTEM FakeFS

struct ChannelDetails {
  char name[32] = {};
  struct { uint8_t secret[32] = {}; } channel;
};

struct DataStoreHost {
  std::vector<ChannelDetails> channels;
  bool getChannelForSave(uint8_t i, ChannelDetails& channel) {
    if (i >= channels.size()) return false;
    channel = channels[i];
    return true;
  }
  bool onChannelLoaded(uint8_t i, const ChannelDetails& channel) {
    if (i != channels.size()) return false;
    channels.push_back(channel);
    return true;
  }
};
struct DataStore {
  FakeFS* _fs;
  FakeFS* _fsExtra = nullptr;
  bool _channels_ready = true;
  FakeFS* _getContactsChannelsFS() const { return _fsExtra ? _fsExtra : _fs; }
  File openRead(FILESYSTEM* fs, const char* filename);
  void loadChannels(DataStoreHost* host);
  bool saveChannels(DataStoreHost* host);
  void migrateToSecondaryFS();
};
'''


TESTS = r'''
static DataStoreHost slots(unsigned count, uint8_t generation) {
  DataStoreHost h;
  for (unsigned i = 0; i < count; ++i) {
    ChannelDetails c;
    std::snprintf(c.name, sizeof(c.name), "ch%u-%u", i, generation);
    for (unsigned j = 0; j < 32; ++j) c.channel.secret[j] = generation + j + i;
    h.channels.push_back(c);
  }
  return h;
}
static Bytes serialize(const DataStoreHost& h) {
  Bytes bytes(h.channels.size() * 68);
  for (unsigned i = 0; i < h.channels.size(); ++i) {
    std::memcpy(&bytes[i * 68 + 4], h.channels[i].name, 32);
    std::memcpy(&bytes[i * 68 + 36], h.channels[i].channel.secret, 32);
  }
  return bytes;
}
static Bytes load(DataStore store) {
  DataStoreHost host;
  store.loadChannels(&host);
  return serialize(host);
}

int main() {
  auto update = slots(4, 9);
  const auto next = serialize(update);
  const auto old = serialize(slots(4, 4));
  const auto older = serialize(slots(4, 2));

  // A complete load is one pass. Never publish the prefix of an interrupted
  // read; a backup may be displayed, but not committed over an unseen primary.
  const auto forty = serialize(slots(40, 2));
  const auto previous = serialize(slots(40, 1));
  auto edit = slots(40, 3);
  for (unsigned slot = 0; slot < 40; ++slot) {
    for (unsigned field : {0, 4, 36}) {
      FakeFS fs;
      fs.files[PRIMARY] = forty;
      fs.files[BACKUP] = previous;
      fs.fail_on_read = 2;
      fs.fail_at_offset = slot * 68 + field;
      CHECK(load(DataStore{&fs}) == forty);
      CHECK(fs.primary_reads == 1);
    }
    for (bool backup : {false, true}) {
      FakeFS fs;
      fs.files[PRIMARY] = forty;
      if (backup) fs.files[BACKUP] = previous;
      fs.fail_on_read = 1;
      fs.fail_at_offset = slot * 68;
      DataStore store{&fs};
      DataStoreHost host;
      const auto original = fs.files;
      store.loadChannels(&host);
      CHECK(serialize(host) == (backup ? previous : Bytes{}));
      fs.fail_on_read = 0;
      CHECK(!store.saveChannels(&edit));
      CHECK(fs.files == original);
      DataStoreHost retried;
      store.loadChannels(&retried);
      CHECK(serialize(retried) == forty);
      CHECK(store.saveChannels(&edit));
      CHECK(fs.files.at(BACKUP) == forty);
    }
  }
  {
    FakeFS fs;
    fs.files[PRIMARY] = serialize(slots(41, 2));
    const auto original = fs.files;
    DataStore store{&fs};
    DataStoreHost host;
    store.loadChannels(&host);
    CHECK(serialize(host) == forty);
    CHECK(!store.saveChannels(&edit));
    CHECK(fs.files == original);
  }
  {
    FakeFS fs;
    fs.files[PRIMARY] = forty;
    fs.open_failure = PRIMARY;
    DataStore store{&fs};
    DataStoreHost host;
    store.loadChannels(&host);
    fs.open_failure.clear();
    CHECK(host.channels.empty() && !store.saveChannels(&edit));
    CHECK(fs.files.at(PRIMARY) == forty);
  }
  {
    FakeFS fs;
    fs.files[PRIMARY] = forty;
    DataStore store{&fs};
    auto refusing = slots(1, 5); // host rejects the first index
    store.loadChannels(&refusing);
    CHECK(!store.saveChannels(&edit));
    CHECK(fs.files.at(PRIMARY) == forty);
  }
  // Legacy files remain readable, but a 0/1/3/4-record temporary generation
  // never beats a committed copy without a durable completion marker.
  for (unsigned n : {0, 1, 3, 4}) {
    FakeFS fs;
    fs.files[BACKUP] = old;
    fs.files[LEGACY] = serialize(slots(n, 7));
    const auto original = fs.files;
    CHECK(load(DataStore{&fs}) == old);
    CHECK(fs.files == original);
  }
  {
    FakeFS fs;
    fs.files[PRIMARY] = old;
    fs.files[LEGACY] = next;
    fs.files[BACKUP] = older;
    CHECK(load(DataStore{&fs}) == old);
    fs.files[PRIMARY].clear();
    CHECK(load(DataStore{&fs}) == older);
    fs.files[PRIMARY] = old;
    std::fill_n(fs.files[PRIMARY].begin() + 4, 32, 'x'); // invalid legacy name
    CHECK(load(DataStore{&fs}) == older);
  }
  {
    FakeFS fs;
    fs.files[LEGACY] = old;
    fs.open_failure = STAGE;
    const auto original = fs.files;
    CHECK(load(DataStore{&fs}) == old); // only surviving legacy copy
    CHECK(!DataStore{&fs}.saveChannels(&update));
    CHECK(fs.files == original);
    fs.open_failure.clear();
    CHECK(DataStore{&fs}.saveChannels(&update));
    CHECK(fs.files.at(LEGACY) == old);
    CHECK(fs.files.at(PRIMARY) == next);
  }
  for (unsigned n : {0, 1, 3, 4}) {
    FakeFS fs;
    fs.files[STAGE] = serialize(slots(n, 9));
    CHECK(load(DataStore{&fs}).empty()); // unpublished data cannot be loaded
  }
  for (unsigned fault = 0; fault < 5; ++fault) {
    FakeFS fs;
    fs.files[PRIMARY] = old;
    fs.files[BACKUP] = older;
    fs.flip_on_flush = fault == 0; // equal-length corruption after flush
    fs.short_write = fault == 1;
    if (fault == 2) fs.read_failure = PRIMARY;
    if (fault == 3) fs.open_failure = PRIMARY;
    if (fault == 4) fs.rename_failure = true;
    CHECK(!DataStore{&fs}.saveChannels(&update));
    CHECK(fs.files.at(PRIMARY) == old);
    CHECK(!fs.exists(STAGE));
  }

  // Cut immediately after each create/write/flush/remove/rename. Across
  // all cuts we recover a whole prior generation or a whole new one.
  // The interrupted first-ever save must not load a partial staging file.
  for (unsigned initial = 0; initial < 3; ++initial) {
    FakeFS start;
    if (initial == 1) start.files[LEGACY] = old;
    if (initial == 2) {
      start.files[PRIMARY] = old;
      start.files[BACKUP] = older;
    }
    // Leftover staging from a previous power cut must not be appended.
    start.files[STAGE] = serialize(slots(1, 6));
    auto steady = start;
    CHECK(DataStore{&steady}.saveChannels(&update));
    CHECK(steady.files.at(PRIMARY) == next);
    CHECK(!steady.exists(STAGE));
    for (unsigned cut = 1; cut <= steady.mutations; ++cut) {
      auto reboot = start;
      reboot.fail_at = cut;
      try {
        DataStore{&reboot}.saveChannels(&update);
        CHECK(false);
      } catch (const PowerCut&) {}
      const auto recovered = load(DataStore{&reboot});
      if (reboot.exists(PRIMARY) && reboot.files.at(PRIMARY) == next) {
        CHECK(recovered == next);
      } else if (initial) {
        CHECK(recovered == old);
      } else {
        CHECK(recovered.empty());
      }
    }
  }
  for (bool readable : {true, false}) {
    // Contacts use the same two-rename publication window. Even a committed
    // empty book is authoritative and must not revive an older set of contacts.
    FakeFS primary;
    primary.files["/contacts3"] = Bytes(152);
    primary.files["/contacts3"][64] = ADV_TYPE_CHAT;
    FakeFS extra;
    extra.files["/contacts3.bak"] = {};
    extra.files["/contacts3.tmp"] = primary.files["/contacts3"];
    if (!readable) extra.open_failure = "/contacts3.bak";
    const auto original = extra.files;
    DataStore store{&primary, &extra};
    store.migrateToSecondaryFS();
    CHECK(extra.files == original && primary.exists("/contacts3"));
    extra.open_failure.clear();
    CHECK(chooseContactCandidate(&extra, "/contacts3", "/contacts3.tmp", "/contacts3.bak")
          == mesh::storage::RecoveryCandidate::BACKUP);
  }
  for (bool readable : {true, false}) {
    // Migration runs before load. Never cover a committed ExtraFS backup
    // with a stale InternalFS conflict, even on a transient read error.
    FakeFS primary;
    primary.files[PRIMARY] = older;
    FakeFS extra;
    extra.files[BACKUP] = old;
    extra.files[STAGE] = next;
    if (!readable) extra.read_failure = BACKUP;
    const auto original = extra.files;
    DataStore store{&primary, &extra};
    store.migrateToSecondaryFS();
    CHECK(extra.files == original);
    CHECK(primary.files.at(PRIMARY) == older);
    extra.read_failure.clear();
    CHECK(load(store) == old);
  }
  {
    // A proven invalid backup is not a reason to strand a valid primary.
    FakeFS primary;
    primary.files[PRIMARY] = old;
    FakeFS extra;
    extra.files[BACKUP] = {0};
    DataStore store{&primary, &extra};
    store.migrateToSecondaryFS();
    CHECK(!primary.exists(PRIMARY));
    CHECK(load(store) == old);
  }
  {
    // The cross-filesystem migration uses the same staging convention.
    FakeFS primary;
    primary.files[PRIMARY] = old;
    FakeFS extra;
    extra.files[LEGACY] = older;
    extra.fail_at = 2; // created staging and copied at least one chunk
    try {
      DataStore store{&primary, &extra}; store.migrateToSecondaryFS();
      CHECK(false);
    } catch (const PowerCut&) {}
    CHECK(primary.files.at(PRIMARY) == old);
    CHECK(extra.files.at(LEGACY) == older);
    CHECK(extra.exists(STAGE));
    DataStore store{&primary, &extra};
    CHECK(load(store) == older);
    store.migrateToSecondaryFS();
    CHECK(!primary.exists(PRIMARY));
    CHECK(extra.files.at(LEGACY) == older);
    CHECK(load(store) == old);
  }
  std::printf("Channel persistence: %u checks passed\n", checks);
}
'''


def run_littlefs(tmp, compiler, code):
    core = Path(os.environ.get("PLATFORMIO_CORE_DIR", Path.home() / ".platformio"))
    packages = Path(os.environ.get("PLATFORMIO_PACKAGES_DIR", core / "packages"))
    library = packages / "framework-arduinoadafruitnrf52/libraries/Adafruit_LittleFS/src/littlefs"
    if not (library / "lfs.c").is_file():
        raise SystemExit(f"Installed Adafruit nRF52 littlefs source required: {library}")
    # Reuse the actual store and the same host/serialization fixture. Only
    # replace the map filesystem with the adapter backed by real littlefs.
    (tmp / "channel_fixtures.h").write_text(
        HARNESS[:HARNESS.index("struct PowerCut")], encoding="utf-8")
    (tmp / "channel_store.inc").write_text(
        "#define FILESYSTEM RamFS\n"
        + HARNESS[HARNESS.index("struct ChannelDetails {"):].replace("FakeFS", "RamFS")
        + code + TESTS[:TESTS.index("int main()")], encoding="utf-8")
    objects = []
    for stem in ("lfs", "lfs_util"):
        obj = tmp / (stem + ".o")
        subprocess.run(["gcc", "-std=c99", "-O2", "-c", str(library / (stem + ".c")),
                        "-o", str(obj)], check=True, timeout=60)
        objects.append(str(obj))
    binary = tmp / "channels-lfs"
    subprocess.run([compiler, "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror",
                    "-pedantic", "-DNRF52_PLATFORM", "-I", str(tmp), "-I", str(ROOT / "src"),
                    "-isystem", str(library), str(ROOT / "tools/channel_persistence_littlefs.cpp"),
                    *objects, "-o", str(binary)], check=True, timeout=60)
    subprocess.run([str(binary)], check=True, timeout=60)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--littlefs", action="store_true", help="also run LittleFS 1.7 on RAM disks")
    args = parser.parse_args()
    compiler = shutil.which("g++")
    if not compiler:
        raise SystemExit("g++ required for channel persistence test")
    with tempfile.TemporaryDirectory(prefix="mesh-channels-") as name:
        tmp = Path(name)
        source = tmp / "test.cpp"
        code = production()
        source.write_text(HARNESS + code + TESTS, encoding="utf-8")
        # Old DataStore::loadChannels had an unused local constant; do not let
        # it mask the actual persistence failure when testing an old checkout.
        old_flags = [] if "struct ChannelFiles" in code else ["-Wno-unused-variable"]
        for flags in (["-DESP32"], ["-DNRF52_PLATFORM"]):
            binary = tmp / "test"
            subprocess.run([compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                            "-pedantic", "-I", str(ROOT / "src"), *flags, *old_flags,
                            str(source), "-o", str(binary)], check=True, timeout=60)
            subprocess.run([str(binary)], check=True, timeout=30)
        if args.littlefs:
            run_littlefs(tmp, compiler, code)


if __name__ == "__main__":
    main()
