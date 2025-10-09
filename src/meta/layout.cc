#include "meta/Layout.h"

#include <unistd.h>

namespace nanofs::meta {

std::string Attr::serialize(const Attr &attr) {
  std::string buf;
  buf.reserve(kSerdeSize);
  buf.append((char *)&attr.mode, sizeof(attr.mode));
  buf.append((char *)&attr.link, sizeof(attr.link));
  buf.append((char *)&attr.size, sizeof(attr.size));
  buf.append((char *)&attr.parentIno, sizeof(attr.parentIno));
  return buf;
}

Attr Attr::deserialize(const std::string_view buf) {
  Attr attr{};
  attr.mode = *reinterpret_cast<const uint16_t *>(buf.data());
  attr.link = *reinterpret_cast<const uint32_t *>(buf.data() + sizeof(attr.mode));
  attr.size = *reinterpret_cast<const uint64_t *>(buf.data() + sizeof(attr.mode) + sizeof(attr.link));
  attr.parentIno =
      *reinterpret_cast<const Ino *>(buf.data() + sizeof(attr.mode) + sizeof(attr.link) + sizeof(attr.size));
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
  entry.type = *reinterpret_cast<const Type *>(buf.data());
  entry.ino = *reinterpret_cast<const Ino *>(buf.data() + sizeof(entry.type));
  return entry;
}

void Entry::toStat(struct stat &stat) {
  stat.st_mode = attr.mode;
  stat.st_nlink = attr.link;
  stat.st_size = attr.size;
}

}  // namespace nanofs::meta