#pragma once

// (C) Copyright Takayama Fumihiko 2018.
// Distributed under the Boost Software License, Version 1.0.
// (See https://www.boost.org/LICENSE_1_0.txt)

// `pqrs::osx::session::monitor` can be used safely in a multi-threaded environment.

#include "session.hpp"
#include <cstdio>
#include <exception>
#include <functional>
#include <optional>
#include <pqrs/dispatcher.hpp>
#include <pqrs/signal_slot/scoped_connection.hpp>
#include <pqrs/signal_slot/signal.hpp>
#include <utility>

namespace pqrs::osx::session {
class monitor final : public dispatcher::extra::dispatcher_client {
private:
  // Keep the guard first so member initialization failures also detach.
  pqrs::dispatcher::extra::dispatcher_client_constructor_exception_guard dispatcher_client_constructor_exception_guard_{*this};

public:
  struct handlers final {
    std::function<void(bool)> on_console_changed{};
  };

  // Handlers run on the dispatcher thread. Keep the returned connection while
  // notifications are needed and reset or destroy it outside its callbacks.
  // Handler exceptions are reported to stderr and delivery continues.
  [[nodiscard]] signal_slot::scoped_connection connect(const handlers& callbacks) {
    return connect(handlers(callbacks));
  }

  [[nodiscard]] signal_slot::scoped_connection connect(handlers&& callbacks) {
    if (!callbacks.on_console_changed) {
      return {};
    }

    std::function<void(bool)> callback;
    callback.swap(callbacks.on_console_changed);
    return on_console_changed_.connect([callback = std::move(callback)](bool on_console) {
      try {
        callback(on_console);
      } catch (const std::exception& error) {
        std::fprintf(stderr, "cpp-osx-session: on_console_changed handler threw: %s\n", error.what());
      } catch (...) {
        std::fputs("cpp-osx-session: on_console_changed handler threw an unknown exception\n", stderr);
      }
    });
  }

  // Methods

  monitor(const monitor&) = delete;

  explicit monitor(std::weak_ptr<dispatcher::dispatcher> weak_dispatcher)
      : dispatcher_client(weak_dispatcher) {
    dispatcher_client_constructor_exception_guard_.initialize();
  }

  ~monitor() override {
    detach_from_dispatcher();
  }

  void async_start(std::chrono::milliseconds check_interval) {
    timer_.start(
        [this] {
          auto old_value = on_console_;

          auto new_value = false;
          if (auto attributes = pqrs::osx::session::find_cg_session_current_attributes()) {
            if (auto v = attributes->get_on_console()) {
              new_value = *v;
            }
          }

          if (old_value != new_value) {
            enqueue_to_dispatcher([this, new_value] {
              on_console_changed_(new_value);
            });
          }

          on_console_ = new_value;
        },
        check_interval);
  }

  void async_stop() {
    timer_.stop();
  }

private:
  signal_slot::signal<void(bool)> on_console_changed_;
  std::optional<bool> on_console_;

  // Construct after potentially throwing members; destruction requires detach.
  dispatcher::extra::timer timer_{*this};
};
} // namespace pqrs::osx::session
