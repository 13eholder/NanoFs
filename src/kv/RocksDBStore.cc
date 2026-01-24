#include "kv/RocksDBStore.h"

#include <rocksdb/options.h>
#include <rocksdb/slice.h>
#include <string_view>

#include "kv/KVStore.h"

namespace nanofs::kv {
namespace {
rocksdb::Slice slice(std::string_view s) { return rocksdb::Slice(s.data(), s.size()); }
std::string_view view(rocksdb::Slice s) { return std::string_view(s.data(), s.size()); }
}  // namespace

Result<std::string> RocksDBStore::get(std::string_view key) {
  rocksdb::ReadOptions op;
  std::string value;
  rocksdb::Status s = db_->Get(op, slice(key), &value);
  if (UNLIKELY(!s.ok())) {
    if (s.IsNotFound()) {
      return makeError(StatusCode::kKVStoreNotFound, s.ToString());
    }
    XLOG(DBG, fmt::format("RocksDBStore get error: {}", s.ToString()));
    return makeError(StatusCode::kKVStoreGetError, s.ToString());
  }
  return value;
}

Result<Void> RocksDBStore::put(std::string_view key, std::string_view value, bool sync) {
  rocksdb::WriteOptions op;
  op.sync = sync;
  rocksdb::Status s = db_->Put(op, slice(key), slice(value));
  if (UNLIKELY(!s.ok())) {
    XLOG(DBG, fmt::format("RocksDBStore put error: {}", s.ToString()));
    return makeError(StatusCode::kKVStoreSetError, s.ToString());
  }
  return Void();
}

Result<Void> RocksDBStore::remove(std::string_view key) {
  rocksdb::WriteOptions op;
  rocksdb::Status s = db_->Delete(op, slice(key));
  if (UNLIKELY(!s.ok())) {
    XLOG(DBG, fmt::format("RocksDBStore remove error: {}", s.ToString()));
    return makeError(StatusCode::kKVStoreSetError, s.ToString());
  }
  return Void();
}

void RocksDBStore::RocksDBBatchOperations::put(std::string_view key, std::string_view value) {
  batch_.Put(slice(key), slice(value));
}
void RocksDBStore::RocksDBBatchOperations::remove(std::string_view key) { batch_.Delete(slice(key)); }
void RocksDBStore::RocksDBBatchOperations::merge(std::string_view key, std::string_view value) {
  batch_.Merge(slice(key), slice(value));
}
void RocksDBStore::RocksDBBatchOperations::clear() { batch_.Clear(); }
Result<Void> RocksDBStore::RocksDBBatchOperations::commit() {
  if (!batch_.HasCommit()) {
    return Void{};
  }
  rocksdb::WriteOptions op;
  rocksdb::Status s = db_.Write(op, &batch_);
  if (UNLIKELY(!s.ok())) {
    XLOG(DBG, fmt::format("RocksDBStore commit error: {}", s.ToString()));
    return makeError(StatusCode::kKVStoreSetError, s.ToString());
  }
  return Void{};
}
void RocksDBStore::RocksDBBatchOperations::destroy() { delete this; }

KVStore::BatchOptionPtr RocksDBStore::createBatchOps() { return BatchOptionPtr{new RocksDBBatchOperations(*db_)}; }

// iter
void RocksDBStore::RocksDBIterator::seek(std::string_view key) { iter_->Seek(slice(key)); }
void RocksDBStore::RocksDBIterator::seekToFirst() { iter_->SeekToFirst(); }
void RocksDBStore::RocksDBIterator::seekToLast() { iter_->SeekToLast(); }
void RocksDBStore::RocksDBIterator::next() { iter_->Next(); }
Result<Void> RocksDBStore::RocksDBIterator::status() const {
  if (UNLIKELY(!iter_->status().ok())) {
    XLOG(DBG, fmt::format("RocksDBStore iterate error: {}", iter_->status().ToString()));
    return makeError(StatusCode::kKVStoreIterateError, iter_->status().ToString());
  }
  return Void{};
}
bool RocksDBStore::RocksDBIterator::valid() const { return iter_->Valid(); }
std::string_view RocksDBStore::RocksDBIterator::key() const { return view(iter_->key()); }
std::string_view RocksDBStore::RocksDBIterator::value() const { return view(iter_->value()); }
void RocksDBStore::RocksDBIterator::destroy() { delete this; }

KVStore::IteratorPtr RocksDBStore::createIterator() {
  return IteratorPtr{new RocksDBIterator{std::unique_ptr<rocksdb::Iterator>{db_->NewIterator(rocksdb::ReadOptions{})}}};
}

std::unique_ptr<KVStore> RocksDBStore::create(KVStoreOptions &options) {
  auto store = std::make_unique<RocksDBStore>();
  auto result = store->init(options);
  if (UNLIKELY(!result)) {
    XLOGF(ERR, "RocksDB create error: {}", result.error());
    return nullptr;
  }
  return store;
}

Result<Void> RocksDBStore::init(KVStoreOptions &kvOptions) {
  rocksdb::Options options;
  options.create_if_missing = kvOptions.rocksdb_create_if_missing;
  options.write_buffer_size = kvOptions.rocksdb_write_buffer_size;
  options.target_file_size_base = kvOptions.rocksdb_max_file_size;
  if (kvOptions.rocksdb_merge_operator != nullptr) {
    options.merge_operator.reset(kvOptions.rocksdb_merge_operator);
  }

  rocksdb::DB *db = nullptr;
  rocksdb::Status s = rocksdb::DB::Open(options, kvOptions.path.string(), &db);
  if (UNLIKELY(!s.ok())) {
    XLOG(DBG, fmt::format("RocksDBStore open error: {}", s.ToString()));
    return makeError(StatusCode::kKVStoreOpenFailed, s.ToString());
  }
  db_.reset(db);
  return Void{};
}

}  // namespace nanofs::kv