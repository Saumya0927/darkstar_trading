# The exchange. There is no globbing so list each new file here
darkstar_component(venue
  SOURCES Outbox.cpp Replayer.cpp
  DEPENDS core darkstar_hft
  TESTS ArrivingOrder_test.cpp DayClock_test.cpp GeneratedDay_test.cpp Outbox_test.cpp Replayer_test.cpp
  DATA_TESTS VenueDay_data_test.cpp
  BENCHES Replayer_bench.cpp)
