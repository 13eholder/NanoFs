#pragma once

#include "common/utils/Result.h"
#include "kv/KVOptions.h"

namespace nanofs::kv {

class KVStore {
 public:
  virtual ~KVStore() = default;

  virtual Result<std::string> get(std::string_view key) = 0;
  virtual Result<Void> put(std::string_view key, std::string_view value, bool sync = false) = 0;
  virtual Result<Void> remove(std::string_view key) = 0;

  class BatchOperations {
   public:
    virtual ~BatchOperations() = default;
    virtual void put(std::string_view key, std::string_view value) = 0;
    virtual void remove(std::string_view key) = 0;
    virtual void merge(std::string_view key, std::string_view value) = 0;
    virtual void clear() = 0;
    virtual Result<Void> commit() = 0;
    virtual void destroy() = 0;
    // default deleter,wrap destroy
    struct Deleter {
      void operator()(BatchOperations *b) { b->destroy(); }
    };
  };
  using BatchOptionPtr = std::unique_ptr<BatchOperations, BatchOperations::Deleter>;
  virtual BatchOptionPtr createBatchOps() = 0;

  class Iterator {
   public:
    virtual ~Iterator() = default;
    virtual void seek(std::string_view key) = 0;
    virtual void seekToFirst() = 0;
    virtual void seekToLast() = 0;
    virtual void next() = 0;
    virtual Result<Void> status() const = 0;
    virtual bool valid() const = 0;
    virtual std::string_view key() const = 0;
    virtual std::string_view value() const = 0;
    virtual void destroy() = 0;
    struct Deleter {
      void operator()(Iterator *it) { it->destroy(); }
    };
  };
  using IteratorPtr = std::unique_ptr<Iterator, Iterator::Deleter>;
  virtual IteratorPtr createIterator() = 0;

  // create a KVStore instance.
  static std::unique_ptr<KVStore> create(KVStoreOptions &options);
};

}  // namespace nanofs::kv