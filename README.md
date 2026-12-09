[![Build Status](https://github.com/pqrs-org/cpp-osx-session/workflows/CI/badge.svg)](https://github.com/pqrs-org/cpp-osx-session/actions)
[![License](https://img.shields.io/badge/license-Boost%20Software%20License-blue.svg)](https://github.com/pqrs-org/cpp-osx-session/blob/main/LICENSE.md)

# cpp-osx-session

Read the current macOS session attributes with `CGSessionCopyCurrentDictionary`
and monitor changes to the session's on-console status.

## Requirements

cpp-osx-session depends the following classes.

- [pqrs::cf::boolean](https://github.com/pqrs-org/cpp-cf-boolean)
- [pqrs::cf::cf_ptr](https://github.com/pqrs-org/cpp-cf-cf_ptr)
- [pqrs::cf::number](https://github.com/pqrs-org/cpp-cf-number)
- [pqrs::cf::string](https://github.com/pqrs-org/cpp-cf-string)
- [pqrs::dispatcher](https://github.com/pqrs-org/cpp-dispatcher)
- [pqrs::signal_slot](https://github.com/pqrs-org/cpp-signal_slot)

## Install

Copy `include/pqrs` and `vendor/vendor/include` directories into your include directory.

## Refreshing vendored dependencies

Run the following command from the repository root.

```shell
make -C vendor update
```
