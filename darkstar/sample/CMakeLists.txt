# The ping pair, the first sample programs. File lists are explicit: list each new file here.
darkstar_component(sample
  SOURCES Config.cpp Messages.cpp Ping.cpp Pong.cpp
  TESTS Config_test.cpp Messages_test.cpp
  SIM_TESTS Ping_sim_test.cpp Pong_sim_test.cpp
  REAL_TESTS Ping_real_test.cpp Pong_real_test.cpp SystemCallFaults_real_test.cpp
  FUZZERS Config_fuzz.cpp Messages_fuzz.cpp)

# The real tests fail chosen system calls through these wrappers (SystemCallFaults.h).
if(TARGET darkstar_sample_real_tests)
  target_link_options(darkstar_sample_real_tests PRIVATE
    -Wl,--wrap=fdatasync -Wl,--wrap=recvmmsg -Wl,--wrap=send -Wl,--wrap=sendto)
endif()
