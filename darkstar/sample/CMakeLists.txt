# The ping pair, the first sample programs. File lists are explicit: list each new file here.
darkstar_component(sample
  SOURCES Config.cpp Messages.cpp Ping.cpp Pong.cpp
  TESTS Config_test.cpp Messages_test.cpp
  SIM_TESTS Ping_sim_test.cpp Pong_sim_test.cpp
  REAL_TESTS Ping_real_test.cpp Pong_real_test.cpp)

# The ping test fails a flush through a wrapped fdatasync.
if(TARGET darkstar_sample_real_tests)
  target_link_options(darkstar_sample_real_tests PRIVATE -Wl,--wrap=fdatasync)
endif()
