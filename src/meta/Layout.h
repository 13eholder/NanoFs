#pragma once

// I${Ino} -> Attr{}
// D${parentIno}${name} -> (Ino,Type) // for read dir

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <folly/hash/Hash.h>
#include <folly/logging/xlog.h>
#include <string>
#include <string_view>
#include <sys/stat.h>

namespace nanofs::meta {

using InodeId = uint64_t;

static constexpr InodeId kRootParentIno = 0;
static constexpr InodeId kRootIno = 1;
static constexpr const char *kRootName = "root";

static constexpr char kInodePrefix = 'I';
static constexpr char kDirEntryPrefix = 'D';
static constexpr char kXattrPrefix = 'X';

inline std::string makeInodeKey(uint64_t ino) {
  auto sz = 1 + sizeof(ino);
  std::string buf;
  buf.reserve(sz);
  buf.append(1, kInodePrefix);
  buf.append((char *)&ino, sizeof(ino));

  return buf;
}

inline std::string makeDirEntryKey(uint64_t parentIno, std::string_view name) {
  auto sz = 1 + sizeof(parentIno) + name.size();
  std::string buf;
  buf.reserve(sz);
  buf.append(1, kDirEntryPrefix);
  buf.append((char *)&parentIno, sizeof(parentIno));
  buf.append(name);

  return buf;
}

inline std::string makeXattrKey(uint64_t ino, std::string_view key) {
  auto sz = 1 + sizeof(ino) + key.size();
  std::string buf;
  buf.reserve(sz);
  buf.append(1, kXattrPrefix);
  buf.append((char *)&ino, sizeof(ino));
  buf.append(key);

  return buf;
}
enum class Type : char { File = 1, Dir = 2 };

struct Attr {
  uint16_t mode;  // TODO(ZMY) 只保留访问权限,文件类型转移到DirEntry
  uint32_t link;
  uint64_t size;
  int atime;
  int mtime;
  int ctime;
  int atimeNsec;
  int mtimeNsec;
  int ctimeNsec;

  InodeId parentIno;

  static Attr defaultDirAttr();
  static Attr defaultFileAttr();

  // 不直接使用sizeof(Attr),防止padding
  static constexpr size_t kSerdeSize =
      sizeof(mode) + sizeof(link) + sizeof(size) + sizeof(atime) * 3 + sizeof(atimeNsec) * 3 + sizeof(parentIno);

  static std::string serialize(const Attr &attr);
  static Attr deserialize(const std::string_view buf);
};

struct DirEntry {
  Type type;
  InodeId ino;
  std::string name;

  DirEntry() = default;
  DirEntry(Type type, InodeId ino)
      : type(type),
        ino(ino) {}

  static constexpr size_t kSerdeSize = sizeof(type) + sizeof(ino);

  static std::string serialize(const DirEntry &entry);

  static DirEntry deserialize(const std::string_view buf);
};

struct Inode {
  Type type;
  InodeId ino;
  Attr attr;
};

struct ChunkId {
  InodeId inodeId;
  uint64_t chunkId;

  bool operator==(const ChunkId &rhs) const { return inodeId == rhs.inodeId && chunkId == rhs.chunkId; }
};

}  // namespace nanofs::meta

namespace std {
template <>
struct hash<nanofs::meta::ChunkId> {
  size_t operator()(const nanofs::meta::ChunkId &chunkId) const {
    return folly::hash::hash_combine(chunkId.inodeId, chunkId.chunkId);
  }
};
}  // namespace std