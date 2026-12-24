# SPDX-License-Identifier: GPL-3.0-or-later
# App logic without any UI dependency: storage, settings, progress, scan session,
# diagnostics, lessons, quizzes, challenges. Unit-tested on PC (tests/unit/app_*).
add_library(faina_applogic STATIC
  src/case_log.cpp
  src/challenges.cpp
  src/diagnostics.cpp
  src/guest_test.cpp
  src/job.cpp
  src/lesson.cpp
  src/memory.cpp
  src/pace.cpp
  src/progress.cpp
  src/quiz.cpp
  src/scan_session.cpp
  src/script_runner.cpp
  src/script_studio.cpp
  src/settings.cpp
  src/storage.cpp
  src/trust_ledger.cpp
  src/thread.cpp)
target_include_directories(faina_applogic PUBLIC include)
target_link_libraries(faina_applogic PUBLIC faina_core)
target_compile_features(faina_applogic PUBLIC cxx_std_17)
if(FAINA_SWITCH)
  target_compile_definitions(faina_applogic PRIVATE _DEFAULT_SOURCE)
else()
  find_package(Threads REQUIRED)
  target_link_libraries(faina_applogic PUBLIC Threads::Threads)
endif()
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(faina_applogic PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-sign-conversion)
  if(FAINA_WARNINGS_AS_ERRORS)
    target_compile_options(faina_applogic PRIVATE -Werror)
  endif()
endif()
