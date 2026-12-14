# The ping pair, the first sample programs. File lists are explicit: list each new file here.
darkstar_component(sample
  SOURCES Config.cpp Messages.cpp Ping.cpp Pong.cpp
  TESTS Config_test.cpp Messages_test.cpp
  SIM_TESTS Ping_sim_test.cpp)
