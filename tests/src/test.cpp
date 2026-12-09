#include <array>
#include <atomic>
#include <boost/ut.hpp>
#include <future>
#include <limits>
#include <pqrs/cf/number.hpp>
#include <pqrs/cf/string.hpp>
#include <pqrs/osx/session.hpp>
#include <pqrs/thread_wait.hpp>
#include <stdexcept>

int main() {
  using namespace boost::ut;
  using namespace boost::ut::literals;

  "attributes"_test = [] {
    {
      pqrs::osx::session::attributes attributes(0);

      expect(!attributes.get_is_root());
      expect(!attributes.get_has_graphic_access());
      expect(!attributes.get_has_tty());
      expect(!attributes.get_is_remote());
    }

    {
      pqrs::osx::session::attributes attributes(sessionIsRoot |
                                                sessionHasGraphicAccess |
                                                sessionHasTTY |
                                                sessionIsRemote);

      expect(attributes.get_is_root());
      expect(attributes.get_has_graphic_access());
      expect(attributes.get_has_tty());
      expect(attributes.get_is_remote());
    }
  };

  "cg_attributes"_test = [] {
    {
      auto dictionary = pqrs::cf::adopt_cf_ptr(CFDictionaryCreateMutable(kCFAllocatorDefault,
                                                                         0,
                                                                         &kCFTypeDictionaryKeyCallBacks,
                                                                         &kCFTypeDictionaryValueCallBacks));

      pqrs::osx::session::cg_attributes attributes(*dictionary);

      expect(attributes.get_console_set() == std::nullopt);
      expect(attributes.get_login_done() == std::nullopt);
      expect(attributes.get_on_console() == std::nullopt);
      expect(attributes.get_user_id() == std::nullopt);
      expect(attributes.get_user_name() == std::nullopt);
    }

    {
      auto dictionary = pqrs::cf::adopt_cf_ptr(CFDictionaryCreateMutable(kCFAllocatorDefault,
                                                                         0,
                                                                         &kCFTypeDictionaryKeyCallBacks,
                                                                         &kCFTypeDictionaryValueCallBacks));
      auto console_set = pqrs::cf::make_cf_number(int64_t(12));
      auto user_id = pqrs::cf::make_cf_number(int64_t(501));
      auto user_name = pqrs::cf::make_cf_string("example");

      CFDictionarySetValue(*dictionary, kCGSessionConsoleSetKey, *console_set);
      CFDictionarySetValue(*dictionary, kCGSessionLoginDoneKey, kCFBooleanTrue);
      CFDictionarySetValue(*dictionary, kCGSessionOnConsoleKey, kCFBooleanFalse);
      CFDictionarySetValue(*dictionary, kCGSessionUserIDKey, *user_id);
      CFDictionarySetValue(*dictionary, kCGSessionUserNameKey, *user_name);

      pqrs::osx::session::cg_attributes attributes(*dictionary);

      expect(attributes.get_console_set() == std::optional<uint32_t>(12));
      expect(attributes.get_login_done() == std::optional<bool>(true));
      expect(attributes.get_on_console() == std::optional<bool>(false));
      expect(attributes.get_user_id() == std::optional<uid_t>(501));
      expect(attributes.get_user_name() == std::optional<std::string>("example"));
    }
  };

  "cg_attributes numeric bounds"_test = [] {
    constexpr auto console_max = int64_t(std::numeric_limits<uint32_t>::max());
    constexpr auto user_id_max = int64_t(std::numeric_limits<uid_t>::max());

    struct test_case final {
      int64_t console_set;
      int64_t user_id;
      bool valid;
    };
    constexpr std::array cases{
        test_case{0, 0, true},
        test_case{console_max, user_id_max, true},
        test_case{-1, -1, false},
        test_case{console_max + 1, user_id_max + 1, false},
    };

    auto dictionary = pqrs::cf::adopt_cf_ptr(CFDictionaryCreateMutable(kCFAllocatorDefault,
                                                                       0,
                                                                       &kCFTypeDictionaryKeyCallBacks,
                                                                       &kCFTypeDictionaryValueCallBacks));
    for (const auto& c : cases) {
      auto console_set = pqrs::cf::make_cf_number(c.console_set);
      auto user_id = pqrs::cf::make_cf_number(c.user_id);
      CFDictionarySetValue(*dictionary, kCGSessionConsoleSetKey, *console_set);
      CFDictionarySetValue(*dictionary, kCGSessionUserIDKey, *user_id);

      pqrs::osx::session::cg_attributes attributes(*dictionary);
      if (c.valid) {
        expect(attributes.get_console_set() == static_cast<uint32_t>(c.console_set));
        expect(attributes.get_user_id() == static_cast<uid_t>(c.user_id));
      } else {
        expect(attributes.get_console_set() == std::nullopt);
        expect(attributes.get_user_id() == std::nullopt);
      }
    }
  };

  "monitor"_test = [] {
    auto time_source = std::make_shared<pqrs::dispatcher::hardware_time_source>();
    auto dispatcher = std::make_shared<pqrs::dispatcher::dispatcher>(time_source);

    auto monitor = std::make_shared<pqrs::osx::session::monitor>(dispatcher);

    auto disconnected = monitor->connect({
        .on_console_changed = [](bool) {
          expect(false);
        },
    });
    disconnected.reset();

    auto throwing = monitor->connect({
        .on_console_changed = [](bool) {
          throw std::runtime_error("test handler error");
        },
    });
    std::promise<bool> notified;
    auto notification = notified.get_future();
    auto connection = monitor->connect({
        .on_console_changed = [&](bool) {
          notified.set_value(dispatcher->dispatcher_thread());
        },
    });

    // The initial poll always publishes a value, regardless of login state.
    monitor->async_start(std::chrono::hours(1));
    if (expect(notification.wait_for(std::chrono::seconds(5)) == std::future_status::ready)) {
      expect(notification.get());
    }

    connection.reset();
    throwing.reset();
    monitor = nullptr;

    dispatcher->terminate();
    dispatcher = nullptr;
  };

  "monitor stop and restart"_test = [] {
    using namespace std::chrono_literals;
    using pqrs::dispatcher::time_point;

    auto time_source = std::make_shared<pqrs::dispatcher::pseudo_time_source>();
    auto dispatcher = std::make_shared<pqrs::dispatcher::dispatcher>(time_source);

    {
      pqrs::osx::session::monitor monitor(dispatcher);
      std::atomic<int> notifications{0};
      auto connection = monitor.connect({
          .on_console_changed = [&](bool) {
            ++notifications;
          },
      });

      const auto drain_through = [&](time_point when) {
        auto drained = pqrs::make_thread_wait();
        expect(monitor.enqueue_to_dispatcher([drained] {
          drained->notify();
        },
                                             when));
        expect(drained->wait_notice_for(5s));
      };

      expect(throws<std::invalid_argument>([&] {
        monitor.async_start(0ms);
      }));
      expect(throws<std::invalid_argument>([&] {
        monitor.async_start(-1ms);
      }));

      monitor.async_start(1h);
      drain_through(dispatcher->when_immediately());
      expect(notifications.load() == 1);

      monitor.async_stop();
      const auto after_poll_deadline = time_point(2h);
      time_source->set_now(after_poll_deadline);
      drain_through(after_poll_deadline);
      expect(notifications.load() == 1);

      monitor.async_start(1h);
      drain_through(dispatcher->when_immediately());
      expect(notifications.load() == 2);
    }

    dispatcher->terminate();
  };

  return 0;
}
