#include "meta/Layout.h"

#include <sys/stat.h>

#include "common/utils/Clock.h"

namespace nanofs::meta {

std::string Attr::serialize(const Attr &attr) {
  std::string buf;
  buf.reserve(kSerdeSize);
  buf.append((char *)&attr.mode, sizeof(attr.mode));
  buf.append((char *)&attr.link, sizeof(attr.link));
  buf.append((char *)&attr.size, sizeof(attr.size));
  buf.append((char *)&attr.atime, sizeof(attr.atime));
  buf.append((char *)&attr.mtime, sizeof(attr.mtime));
  buf.append((char *)&attr.ctime, sizeof(attr.ctime));
  buf.append((char *)&attr.atimeNsec, sizeof(attr.atimeNsec));
  buf.append((char *)&attr.mtimeNsec, sizeof(attr.mtimeNsec));
  buf.append((char *)&attr.ctimeNsec, sizeof(attr.ctimeNsec));
  buf.append((char *)&attr.parentIno, sizeof(attr.parentIno));
  return buf;
}

Attr Attr::deserialize(const std::string_view buf) {
  Attr attr{};
  auto data = buf.data();

  attr.mode = *reinterpret_cast<const uint16_t *>(data);
  data += sizeof(attr.mode);

  attr.link = *reinterpret_cast<const uint32_t *>(data);
  data += sizeof(attr.link);

  attr.size = *reinterpret_cast<const uint64_t *>(data);
  data += sizeof(attr.size);

  attr.atime = *reinterpret_cast<const int32_t *>(data);
  data += sizeof(attr.atime);

  attr.mtime = *reinterpret_cast<const int32_t *>(data);
  data += sizeof(attr.mtime);

  attr.ctime = *reinterpret_cast<const int32_t *>(data);
  data += sizeof(attr.ctime);

  attr.atimeNsec = *reinterpret_cast<const int32_t *>(data);
  data += sizeof(attr.atimeNsec);

  attr.mtimeNsec = *reinterpret_cast<const int32_t *>(data);
  data += sizeof(attr.mtimeNsec);

  attr.ctimeNsec = *reinterpret_cast<const int32_t *>(data);
  data += sizeof(attr.ctimeNsec);

  attr.parentIno = *reinterpret_cast<const InodeId *>(data);

  return attr;
}

Attr Attr::defaultDirAttr() {
  Attr attr{};
  attr.mode = S_IFDIR | 0755;
  attr.link = 1;  // TODO(ZMY): 支持 . 和 ..
  attr.size = 4096;

  auto [sec, nano] = nowSecAndNano();
  attr.mtime = attr.ctime = attr.atime = sec;
  attr.mtimeNsec = attr.ctimeNsec = attr.atimeNsec = nano;

  return attr;
}

Attr Attr::defaultFileAttr() {
  Attr attr{};
  attr.mode = S_IFREG | 0644;
  attr.link = 1;
  attr.size = 0;

  auto [sec, nano] = nowSecAndNano();
  attr.mtime = attr.ctime = attr.atime = sec;
  attr.mtimeNsec = attr.ctimeNsec = attr.atimeNsec = nano;
  return attr;
}

std::string DirEntry::serialize(const DirEntry &entry) {
  std::string buf;
  buf.reserve(kSerdeSize);
  buf.append((char *)&entry.type, sizeof(entry.type));
  buf.append((char *)&entry.ino, sizeof(entry.ino));
  return buf;
}

DirEntry DirEntry::deserialize(const std::string_view buf) {
  DirEntry entry{};
  auto data = buf.data();

  entry.type = *reinterpret_cast<const Type *>(buf.data());
  data += sizeof(entry.type);

  entry.ino = *reinterpret_cast<const InodeId *>(data);
  return entry;
}

}  // namespace nanofs::meta