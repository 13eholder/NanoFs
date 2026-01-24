#pragma once

#include <memory>

#include "common/utils/Result.h"
#include "kv/KVOptions.h"
#include "kv/KVStore.h"
#include "leveldb/db.h"
#include "leveldb/write_batch.h"

namespace nanofs::kv {

class LevelDBStore : public KVStore {
 public:
  LevelDBStore() = default;
  ~LevelDBStore() override = default;

  Result<std::string> get(std::string_view key) override;
  Result<Void> put(std::string_view key, std::string_view value, bool sync = false) override;
  Result<Void> remove(std::string_view key) override;

  class LevelDBBatchOperations : public BatchOperations {
   public:
    explicit LevelDBBatchOperations(leveldb::DB &db)
        : db_(db) {}
    ~LevelDBBatchOperations() override = default;
    void put(std::string_view key, std::string_view value) override;
    void remove(std::string_view key) override;
    void merge(std::string_view key, std::string_view value) override;
    void clear() override;
    Result<Void> commit() override;
    void destroy() override;

   private:
    leveldb::DB &db_;
    leveldb::WriteBatch batch_;
  };

  BatchOptionPtr createBatchOps() override;

  class LevelDBIterator : public Iterator {
   public:
    LevelDBIterator(std::unique_ptr<leveldb::Iterator> iter)
        : iter_(std::move(iter)) {}
    ~LevelDBIterator() override = default;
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
    std::unique_ptr<leveldb::Iterator> iter_;
  };

  IteratorPtr createIterator() override;

  static std::unique_ptr<KVStore> create(KVStoreOptions &options);

 protected:
  // 将变量创建和构造分离开
  Result<Void> init(KVStoreOptions &kvOptions);

 private:
  std::unique_ptr<leveldb::DB> db_;
};

}  // namespace nanofs::kv