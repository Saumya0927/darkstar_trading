# Codecs for ITCH, MoldUDP64, SoupBinTCP and OUCH. There is no globbing so list each new file here
darkstar_component(messages
  SOURCES DayReader.cpp Itch.cpp MoldUdp64.cpp OrderSession.cpp Ouch.cpp Reassembler.cpp SoupBinTcp.cpp Text.cpp
  TESTS Fields_test.cpp ItchBook_test.cpp ItchReference_test.cpp ItchDispatch_test.cpp
        DayReader_test.cpp MoldUdp64_test.cpp OrderSession_test.cpp
        Ouch_test.cpp Reassembler_test.cpp SoupBinTcp_test.cpp
  DATA_TESTS ItchDay_data_test.cpp
  FUZZERS DayReader_fuzz.cpp Itch_fuzz.cpp MoldUdp64_fuzz.cpp Ouch_fuzz.cpp SoupBinTcp_fuzz.cpp
  BENCHES Itch_bench.cpp Ouch_bench.cpp)

darkstar_golden(ItchDay INPUT golden/ItchDay.in EXPECTED golden/ItchDay.txt RENDER ItchDay_golden.cpp
  LIBS darkstar_messages)
darkstar_golden(MoldUdp64 INPUT golden/MoldUdp64.in EXPECTED golden/MoldUdp64.txt
  RENDER MoldUdp64_golden.cpp LIBS darkstar_messages)
darkstar_golden(SoupBinTcp INPUT golden/SoupBinTcp.in EXPECTED golden/SoupBinTcp.txt
  RENDER SoupBinTcp_golden.cpp LIBS darkstar_messages)
darkstar_golden(Ouch INPUT golden/Ouch.in EXPECTED golden/Ouch.txt RENDER Ouch_golden.cpp
  LIBS darkstar_messages)
