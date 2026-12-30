# Codecs for ITCH, MoldUDP64, SoupBinTCP and OUCH. There is no globbing so list each new file here
darkstar_component(messages
  SOURCES DayReader.cpp Itch.cpp Text.cpp
  TESTS Fields_test.cpp ItchBook_test.cpp ItchReference_test.cpp ItchDispatch_test.cpp
        DayReader_test.cpp
  DATA_TESTS ItchDay_data_test.cpp
  FUZZERS Itch_fuzz.cpp DayReader_fuzz.cpp
  BENCHES Itch_bench.cpp)

darkstar_golden(ItchDay INPUT golden/ItchDay.in EXPECTED golden/ItchDay.txt RENDER ItchDay_golden.cpp
  LIBS darkstar_messages)
