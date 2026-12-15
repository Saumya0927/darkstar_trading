# The ping pair, the first sample programs. File lists are explicit: list each new file here.
darkstar_component(sample
  SOURCES Config.cpp Messages.cpp Pong.cpp
  TESTS Config_test.cpp Messages_test.cpp
  SIM_TESTS Pong_sim_test.cpp
  REAL_TESTS Pong_real_test.cpp)
