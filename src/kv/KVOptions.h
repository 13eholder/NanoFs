#pragma once

#include <cstddef>

#include "common/utils/Path.h"
#include "third_party/rocksdb/include/rocksdb/merge_operator.h"

namespace nanofs::kv {

struct KVStoreOptions {
  enum KVStoreType {
    kLevelDB = 0,
    kRocksDB = 1,
  };
  KVStoreType type;
  Path path;

  bool leveldb_create_if_missing = true;
  size_t leveldb_write_buffer_size = 16 * 1024 * 1024;
  size_t leveldb_max_file_size = 16 * 1024 * 1024;

  bool rocksdb_create_if_missing = true;
  size_t rocksdb_write_buffer_size = 16 * 1024 * 1024;
  size_t rocksdb_max_file_size = 16 * 1024 * 1024;
  rocksdb::MergeOperator *rocksdb_merge_operator = nullptr;
};

}  // namespace nanofs::kv