#ifndef SERVER_SERVER_SNAPSHOT_TEST_HOOKS_HPP_
#define SERVER_SERVER_SNAPSHOT_TEST_HOOKS_HPP_

#include <functional>
#include <memory>

namespace lumice {

class Server;
class ServerImpl;

// Internal, scoped synchronization probes; not part of the exported C API. Install before
// starting readers and destroy after joining them. Callbacks run on the acquiring/control
// thread at the named boundary, with consumer_mutex_ released. after_freeze still holds
// the snapshot-pass lock: do not acquire another frame or reuse consumers on that thread.
// after_filtered_dirty runs on the consumer thread between the dirty/valid writes,
// holding consumer_mutex_; it may wait for a reader to queue, but never for it to finish.
class ServerSnapshotTestHooks {
 public:
  explicit ServerSnapshotTestHooks(Server& server, std::function<void()> after_freeze = {},
                                   std::function<void()> after_load = {}, std::function<void()> before_reuse = {},
                                   std::function<void()> after_filtered_dirty = {});
  ~ServerSnapshotTestHooks();
  ServerSnapshotTestHooks(const ServerSnapshotTestHooks&) = delete;
  ServerSnapshotTestHooks& operator=(const ServerSnapshotTestHooks&) = delete;

  bool ConsumerLockContended() const;

 private:
  friend class ServerImpl;
  std::shared_ptr<ServerImpl> impl_;
  std::function<void()> after_freeze_;
  std::function<void()> after_load_;
  std::function<void()> before_reuse_;
  std::function<void()> after_filtered_dirty_;
};

}  // namespace lumice

#endif  // SERVER_SERVER_SNAPSHOT_TEST_HOOKS_HPP_
