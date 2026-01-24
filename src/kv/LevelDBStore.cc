#include "kv/LevelDBStore.h"

#include <folly/logging/xlog.h>
#include <memory>
#include <string_view>
#include <utility>

#include "common/utils/Define.h"
#include "common/utils/Path.h"
#include "kv/KVStore.h"
#include "leveldb/options.h"
#include "leveldb/slice.h"
#include "leveldb/status.h"

namespace nanofs::kv {
namespace {
leveldb::Slice slice(std::string_view s) { return leveldb::Slice(s.data(), s.size()); }
std::string_view view(leveldb::Slice s) { return std::string_view(s.data(), s.size()); }

}  // namespace

Result<std::string> LevelDBStore::get(std::string_view key) {
  leveldb::ReadOptions op;
  std::string value;
  leveldb::Status s = db_->Get(op, slice(key), &value);
  if (UNLIKELY(!s.ok())) {
    if (s.IsNotFound()) {
      return makeError(StatusCode::kKVStoreNotFound, s.ToString());
    }
    XLOG(DBG, fmt::format("LevelDBStore get error: {}", s.ToString()));
    return makeError(StatusCode::kKVStoreGetError, s.ToString());
  }
  return value;
}
Result<Void> LevelDBStore::put(std::string_view key, std::string_view value, bool sync) {
  leveldb::WriteOptions op;
  op.sync = sync;
  leveldb::Status s = db_->Put(op, slice(key), slice(value));
  if (UNLIKELY(!s.ok())) {
    XLOG(DBG, fmt::format("LevelDBStore put error: {}", s.ToString()));
    return makeError(StatusCode::kKVStoreSetError, s.ToString());
  }
  return Void();
}

Result<Void> LevelDBStore::remove(std::string_view key) {
  leveldb::WriteOptions op;
  leveldb::Status s = db_->Delete(op, slice(key));
  if (UNLIKELY(!s.ok())) {
    XLOG(DBG, fmt::format("LevelDBStore remove error: {}", s.ToString()));
    return makeError(StatusCode::kKVStoreSetError, s.ToString());
  }
  return Void();
}

void LevelDBStore::LevelDBBatchOperations::put(std::string_view key, std::string_view value) {
  batch_.Put(slice(key), slice(value));
}
void LevelDBStore::LevelDBBatchOperations::remove(std::string_view key) { batch_.Delete(slice(key)); }
void LevelDBStore::LevelDBBatchOperations::merge(NANOFS_UNUSED std::string_view key,
                                                 NANOFS_UNUSED std::string_view value) {}

void LevelDBStore::LevelDBBatchOperations::clear() { batch_.Clear(); }
Result<Void> LevelDBStore::LevelDBBatchOperations::commit() {
  if (batch_.ApproximateSize() == 0) {
    return Void{};
  }
  leveldb::WriteOptions op;
  leveldb::Status s = db_.Write(op, &batch_);
  if (UNLIKELY(!s.ok())) {
    XLOG(DBG, fmt::format("LevelDBStore commit error: {}", s.ToString()));
    return makeError(StatusCode::kKVStoreSetError, s.ToString());
  }
  return Void{};
}
void LevelDBStore::LevelDBBatchOperations::destroy() { delete this; }

KVStore::BatchOptionPtr LevelDBStore::createBatchOps() { return BatchOptionPtr{new LevelDBBatchOperations(*db_)}; }

void LevelDBStore::LevelDBIterator::seek(std::string_view key) { iter_->Seek(slice(key)); }
void LevelDBStore::LevelDBIterator::seekToFirst() { iter_->SeekToFirst(); }
void LevelDBStore::LevelDBIterator::seekToLast() { iter_->SeekToLast(); }
void LevelDBStore::LevelDBIterator::next() { iter_->Next(); }
Result<Void> LevelDBStore::LevelDBIterator::status() const {
  if (UNLIKELY(!iter_->status().ok())) {
    XLOG(DBG, fmt::format("LevelDBStore iterate error: {}", iter_->status().ToString()));
    return makeError(StatusCode::kKVStoreIterateError, iter_->status().ToString());
  }
  return Void{};
}
bool LevelDBStore::LevelDBIterator::valid() const { return iter_->Valid(); }
std::string_view LevelDBStore::LevelDBIterator::key() const { return view(iter_->key()); }
std::string_view LevelDBStore::LevelDBIterator::value() const { return view(iter_->value()); }
void LevelDBStore::LevelDBIterator::destroy() { delete this; }

KVStore::IteratorPtr LevelDBStore::createIterator() {
  return IteratorPtr{new LevelDBIterator(std::unique_ptr<leveldb::Iterator>(db_->NewIterator(leveldb::ReadOptions())))};
}

Result<Void> LevelDBStore::init(KVStoreOptions &kvOptions) {
  leveldb::Options options;
  options.create_if_missing = kvOptions.leveldb_create_if_missing;
  options.write_buffer_size = kvOptions.leveldb_write_buffer_size;
  options.max_file_size = kvOptions.leveldb_max_file_size;

  leveldb::DB *db = nullptr;
  leveldb::Status s = leveldb::DB::Open(options, kvOptions.path.string(), &db);
  if (UNLIKELY(!s.ok())) {
    auto msg = fmt::format("LevelDB open error: {}", s.ToString());
    XLOG(ERR, msg);
    return makeError(StatusCode::kKVStoreOpenFailed, std::move(msg));
  }

  db_.reset(db);
  return Void{};
}

std::unique_ptr<KVStore> LevelDBStore::create(KVStoreOptions &options) {
  auto store = std::make_unique<LevelDBStore>();
  auto result = store->init(options);
  if (UNLIKELY(!result)) {
    XLOGF(ERR, "LevelDB create error: {}", result.error());
    return nullptr;
  }
  return store;
}

}  // namespace nanofs::kv