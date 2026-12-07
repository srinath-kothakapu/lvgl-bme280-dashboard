#!/bin/sh
# Build with gcov, run all tests, write the coverage report to coverage/.
# Needs gcovr (pip install gcovr).
set -e
cmake -S . -B build-cov -G Ninja -DENABLE_COVERAGE=ON
cmake --build build-cov
find build-cov -name '*.gcda' -delete
ctest --test-dir build-cov --output-on-failure
mkdir -p coverage
# only my own code: the SDL window isn't run in tests, LVGL/FreeRTOS/Unity aren't mine
gcovr --root . --filter 'src/' --exclude 'src/port/display_sdl.c' \
      --html-details coverage/index.html \
      --markdown coverage/summary.md \
      --cobertura coverage/coverage.xml \
      --print-summary \
      --fail-under-line 90
