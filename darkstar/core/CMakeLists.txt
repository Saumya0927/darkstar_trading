# What the trading system's threads and processes share. There is no globbing so list each new file here
darkstar_component(core
  DEPENDS messages
  TESTS Ring_test.cpp
  REAL_TESTS Ring_real_test.cpp
  KERNEL_TESTS Ring_kernel_test.cpp
  BENCHES Ring_bench.cpp)
