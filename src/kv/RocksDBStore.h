#pragma once

#include <memory>

#include "kv/KVStore.h"
#include "third_party/rocksdb/include/rocksdb/db.h"

namespace nanofs::kv {
class RocksDBStore : public KVStore {
 public:
  RocksDBStore() = default;
  ~RocksDBStore() override = default;
  /// General
  Result<std::string> get(std::string_view key) override;
  Result<Void> put(std::string_view key, std::string_view value, bool sync = false) override;
  Result<Void> remove(std::string_view key) override;
  /// Batch
  class RocksDBBatchOperations : public BatchOperations {
   public:
    explicit RocksDBBatchOperations(rocksdb::DB &db)
        : db_(db) {}
    ~RocksDBBatchOperations() override = default;
    void put(std::string_view key, std::string_view value) override;
    void remove(std::string_view key) override;
    void merge(std::string_view key, std::string_view value) override;
    void clear() override;
    Result<Void> commit() override;
    void destroy() override;

   private:
    rocksdb::DB &db_;
    rocksdb::WriteBatch batch_;
  };
  BatchOptionPtr createBatchOps() override;
  /// Iterator
  class RocksDBIterator : public Iterator {
   public:
    RocksDBIterator(std::unique_ptr<rocksdb::Iterator> iter)
        : iter_(std::move(iter)) {}
    ~RocksDBIterator() override = default;
    void seek(std::string_view key) override;
    void seekToFirst() override;
    void seekToLast() override;
    void next() override;
    Result<Void> status() const override;
    bool valid() const override;
    std::string_view key() const override;
    std::string_view value() const override;
    void destroy() override;

   private:
    std::unique_ptr<rocksdb::Iterator> iter_;
  };
  IteratorPtr createIterator() override;

  static std::unique_ptr<KVStore> create(KVStoreOptions &options);

 private:
  Result<Void> init(KVStoreOptions &kvOptions);

  std::unique_ptr<rocksdb::DB> db_;
};
}  // namespace nanofs::kv