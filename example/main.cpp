#include <csignal>
#include <iostream>
#include <pqrs/osx/autorelease_pool.hpp>
#include <pqrs/osx/session.hpp>
#include <pqrs/thread_wait.hpp>

namespace {
auto global_wait = pqrs::make_thread_wait();
}

int main() {
  std::signal(SIGINT, [](int) {
    global_wait->notify();
  });

  // ============================================================
  // cg

  if (auto attributes = pqrs::osx::session::find_cg_session_current_attributes()) {
    std::cout << "current_attributes: " << std::endl;
    if (auto& v = attributes->get_console_set()) {
      std::cout << "  console_set: " << *v << std::endl;
    }
    if (auto& v = attributes->get_login_done()) {
      std::cout << "  login_done: " << *v << std::endl;
    }
    if (auto& v = attributes->get_on_console()) {
      std::cout << "  on_console: " << *v << std::endl;
    }
    if (auto& v = attributes->get_user_id()) {
      std::cout << "  user_id: " << *v << std::endl;
    }
    if (auto& v = attributes->get_user_name()) {
      std::cout << "  user_name: " << *v << std::endl;
    }
  } else {
    std::cout << "cg_session_current_attributes: std::nullopt" << std::endl;
  }

  // ============================================================
  // monitor

  auto time_source = std::make_shared<pqrs::dispatcher::hardware_time_source>();
  auto dispatcher = std::make_shared<pqrs::dispatcher::dispatcher>(
      time_source,
      pqrs::osx::autorelease_pool::execute_with_autorelease_pool);

  auto monitor = std::make_shared<pqrs::osx::session::monitor>(dispatcher);

  auto connection = monitor->connect({
      .on_console_changed = [](bool on_console) {
        std::cout << "on_console_changed: " << on_console << std::endl;
      },
  });

  monitor->async_start(std::chrono::milliseconds(1000));

  // ============================================================

  global_wait->wait_notice();

  // ============================================================

  connection.reset();
  monitor = nullptr;

  dispatcher->terminate();
  dispatcher = nullptr;

  std::cout << "finished" << std::endl;

  return 0;
}
